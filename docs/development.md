# 开发与维护

本文面向修改或重新构建 `MOLockRange.dll` 的开发者。使用者只需读各功能文档和
[README](../README.md)。

## 构建指纹

`build.py` 在动手前校验以下文件/构建（不同于运行时的校验，二者都保留）：

| 对象 | SHA-256 |
|---|---|
| `gamemd.exe` | `7cd005d263fde203d9c84548200a057a8df61d724da3c6bd1e521eeb61cd0747` |
| Project B48 `Phobos.dll` | `517aea49a65508cc5bd5230e4d7006d5ba28280046e49892e84e3e26545a3f4f` |
| `0.5.0.0-alpha2` `Phobos.dll` | `923d0f72e0149ee4196c0a79612a90877039e9bd6e2e716b6f29570ff270a5c7` |

`Phobos.dll` 还必须在内存中匹配 TDS 时间戳、`SizeOfImage` 和 CodeView GUID：
B48：timestamp `0x6ab130a5` / size `0x176000` / CV RVA `0x14282c`；
alpha2：timestamp `0x6aca30a1` / size `0x1c1000` / CV RVA `0x1692e4`。
`LockRange`/`Jet*` 逻辑还会检查 B48/alpha2 导出的
`AircraftClass_MissionAttack_WeaponRangeCheck2`；不匹配的 Phobos 会让这些扩展安全地
停用（`supportedBuild()` 失败）。`SyringeHandshake` 对 `gamemd.exe` 校验文件大小、
时间戳和 CRC，不匹配时不会加载。

## 文件与职责

| 文件 | 职责 |
|---|---|
| `lock_range.cpp` | 射程加成的 5 个入口、`TechnoExt`/`TypeExtData` 读取、`EngineerRepairTick`、`SyringeHandshake` 与 `.syhks00` hook 表 |
| `jet_combat.cpp` | 飞机双弹仓、武器槽、补给、HUD、区域警戒等 `Jet*` 回调 |
| `syringe_abi.h` | `Registers`（10 个 DWORD）与 `Handshake` 结构；导出声明 |
| `range_test.cpp` | 32 位测试入口 `testMain`，内嵌从 `gamemd.exe` 取得的原指令，测试射程与工程师维修 |
| `jet_test.cpp` | `jetTests()`，提供飞机/武器/机库 mock 并测试战机扩展 |
| `build.py` | 指纹检查、hook 边界/重叠检查、编译链接、测试运行、安装 |

## Hook 表

`lock_range.cpp` 的 `.syhks00` 小节登记了全部 24 个 hook。Syringe 回调返回 0 时
重放 `build.py` 中记录的原始指令。地址与原始字节若与这里不一致，`build.py` 会拒绝
继续。

| 回调 | 地址 | 字节数 | 原始字节（`build.py` `SITES`） |
|---|---:|---:|---|
| `LockRangeTarget` | `0x6F72E3` | 6 | `8b83a0000000` |
| `LockRangeGroundApproach` | `0x4D56E6` | 6 | `81ff00020000` |
| `LockRangeAirPosition` | `0x419808` | 6 | `8d4c24708bf8` |
| `LockRangeAirApproach` | `0x418131` | 6 | `8b86b4020000` |
| `LockRangeAirTiming` | `0x418BAE` | 5 | `0500040000` |
| `JetCreated` | `0x413F68` | 6 | `8bc65f5e5d5b` |
| `JetLoaded` | `0x41B591` | 6 | `8d8ec4060000` |
| `JetTick` | `0x414BB9` | 6 | `8b86ac000000` |
| `JetReload` | `0x6FB061` | 6 | `ff9224010000` |
| `JetDockReload` | `0x6F4CC8` | 6 | `89befc020000` |
| `JetDrawAmmo` | `0x70A368` | 6 | `8b98e4030000` |
| `JetAttack` | `0x5B3176` | 6 | `ff9210020000` |
| `JetPatrol` | `0x5B31DC` | 6 | `ff9220020000` |
| `JetSelect` | `0x6F3356` | 6 | `8a88d50c0000` |
| `JetSelect`（主/副分支） | `0x6F338B` | 6 | `8b166a018bce` |
| `JetCanFire` | `0x41A9ED` | 5 | `8b4c241450` |
| `JetPatrolThreats` | `0x6F8F29` | 7 | `f6c701897c2414` |
| `JetPatrolCandidate` | `0x6F7D90` | 6 | `8a8681000000` |
| `JetPatrolBuildings` | `0x6F85C8` | 5 | `837c244c06` |
| `JetChecksum` | `0x41B648` | 7 | `0fbe86d3060000` |
| `JetFollowupShot` | `0x4186E2` | 6 | `8b1189542448` |
| `JetLaserOrigin` | `0x6FD366` | 6 | `8b4c244c85c9` |
| `JetPlanNext` | `0x6385C0` | 6 | `81ece0000000` |
| `EngineerRepairTick` | `0x6F9E55` | 5 | `568bf133ed` |

`EngineerRepairTick` 挂在 Phobos `TechnoClass_AI` 的入口 `0x6F9E50` 5 字节钩子之后；
`build.py` 会读取各 DLL 的 `.syhks00` 与 `.inj` 记录，保证本扩展的 hook 不与
Phobos/Ares/其他已加载 DLL 重叠或包含相对分支。

## 两版 Phobos 的行为偏移

| 字段 | B48 | 0.5-alpha2 |
|---|---:|---:|
| `TechnoExt` 在 TechnoClass 的偏移 | `0x34C` | `0x18` |
| `TechnoExt::TypeExtData` | `0x0C` | `0x18` |
| AE 列表首指针在 `TechnoExt` 的偏移 | `0x20` | `0x2C` |
| AE 的 discarded 标志 | `0x45` | `0x49` |
| 飞机弹药格 X 偏移 | `0x50C` | `0x44C` |
| 飞机弹药格 Y 偏移 | `0x510` | `0x450` |

`Layout` 表在 `lock_range.cpp`。Phobos 的 `TypeExtData` 的 `OwnerObject` 在 `+0x04`，
TechnoType ID 从 `type+0x24` 起是 `char[0x18]`。AE 本身：`type` 在 `+0x18`、`sourceHouse`
在 `+0x20`、`target` 在 `+0x28`；活动标志使用首 DWORD 与 `+0x33`。

`AircraftClass` 在内存里额外使用的 3 个对齐字节：`0x6CB` 为空空容量，`0x6D6` 为
空空余量，`0x6D7` 为 lastAir/返航/rebind 状态。`0x6C4` 是共享的 TechnoType 指针，
`0x6C8` 为待扣弹，`0x6D2` 为攻击飞行锁。对象总大小为 `0x6D8`。

工程师维修使用的结构偏移（YRpp 原版 32 位对象布局）：

| 项目 | 偏移 |
|---|---:|
| `ObjectClass::Health` | `0x6C` |
| `ObjectClass::NextObject` | `0x30` |
| `TechnoClass::Passengers.NumPassengers` | `0x114` |
| `TechnoClass::Passengers.FirstPassenger` | `0x118` |
| `TechnoTypeClass::Strength` | `0xA0` |
| `InfantryTypeClass::Engineer` | `0xEC3` |
| `Unsorted::CurrentFrame` | 绝对 `0xA8ED84`（base + `0x68ED84`） |
| `CCINIClass::ReadBool` | `0x5295F0`（base + `0x1295F0`） |
| `CCINIClass::ReadInteger` | `0x5276D0`（base + `0x1276D0`） |
| `CCINIClass::INI_Rules` | 绝对 `0x887048`（base + `0x487048`） |

这些是 `build.py` 的测试 fixture 也要对齐的地址（`ini-fixture.ld` 里
`.mockread` 在 `0x5276D0`、`.mockstring` 在 `0x528A10`、`.mockbool` 在 `0x5295F0`、
`.inirules` 在 `0x887048`）。

## 构建流水线

`python -B tools_us/lock_range/build.py [--legacy path] [--alpha2 path] [--bin dir] [--install]`

1. `check_inputs`：校验 `gamemd.exe` 与两版 Phobos 的哈希；用 `pefile` 读各 DLL 的
   `.syhks00`/`.patch` 记录，用 `capstone` 确认每个 hook 的原始指令完整且不含相对
   分支；检查所有 `SITES` 是否与已加载 DLL 的 hook 冲突。
2. 用 i386 MinGW-w64 g++ 以 `-Os -Wall -Wextra -Werror` 编译
   `lock_range.cpp`、`jet_combat.cpp`。链接只导入 `kernel32.dll`。
3. 解析导出的 `.syhks00`，确认每个 hook 回调都是 DLL 导出，且站点数量与
   `SITES` 一致；确认 `SyringeHandshake` 存在。
4. 生成并链接 32 位 `range_test.exe`（无 strace、无外部 DLL），用三个模式运行：
   legacy / alpha2 / unknown。`unknown` 模式只在内存里改 CodeView GUID，必须安全
   拒绝扩展。
5. `--install` 仅在以上全部成功后原子替换根目录 `MOLockRange.dll`。

测试依赖被 `.incbin` 引入的 `gamemd.exe` 原始指令（工作目录为游戏根目录），所以
请保持本仓库位于 `<游戏根目录>/tools_us/lock_range` 或自行复制相同的目录层级。
`--legacy`/`--alpha2` 可指向任意位置由你保管的匹配 `Phobos.dll`；仓库不附带
Phobos、Ares、Syringe 或游戏可执行文件。

## 更新引擎时的清单

1. **不能只改哈希。** 先用匹配的符号文件 / Phobos 源码重新核对上面所有偏移和
   hook 上下文。
2. 在 `build.py` 里更新 `SITES` 原始字节和 `PHOBOS`、`EXPECTED` 哈希、`Layout`。
   新版本若改变 `TechnoExt` 字段，也要更新 `range_test.cpp` 的 `extOffset` 等。
3. 检查周边 hook 是否重叠（`check_overlap` 会把本扩展与已加载 DLL 一起检查）；
   拒绝相对分支。
4. 同步 `range_test.cpp`/`jet_test.cpp` 的 mock 字段和 `ini-fixture.ld` 的地址。
5. `python -B tools_us/lock_range/build.py --install`，三个模式都通过后才发布。
6. 更新本文件、`README.md` 的支持版本表与各功能文档。

## 已知风险

- 这是对内存对象直接读写的游戏扩展，不保证与未列出的其他扩展兼容。
- 所有测试为离线 32 位回调测试；真实对局、存档往返、联机同步和各子模组的完整
  交互仍需实机验证。
- 选择 GPL-3.0-or-later 以兼容 Phobos 生态；若再分发请保留 [LICENSE](../LICENSE)。
