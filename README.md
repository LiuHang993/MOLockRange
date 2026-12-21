# MOLockRange

> **已拆分（2026-12-21）**：本仓库保留旧的合并版作为历史归档，新用户建议使用三个独立仓库：
> [MOAERange](https://github.com/LiuHang993/MOAERange)（AE 射程加成）、
> [MOAirCombat](https://github.com/LiuHang993/MOAirCombat)（双弹仓与空战）、
> [MOEngineerRepair](https://github.com/LiuHang993/MOEngineerRepair)（工程师车内维修）。
> 三个独立 DLL 的 hook 互不重叠，可以同时安装；旧的合并版 `MOLockRange.dll` 与它们功能重复，
> 不要与拆分版同时安装。

面向《红色警戒 2：尤里的复仇》/ 心灵终结（Mental Omega）的 32 位 Syringe 扩展 DLL。  
在 Ares 3.0 + Phobos 环境下，这个 DLL 提供三组彼此独立的扩展：

| 扩展 | 一句话说明 | 主要 INI 键 |
|---|---|---|
| **AE 射程加成** | 攻击方对带有特定 Phobos `AttachEffect` 的敌人获得额外射程 | `RangeBonus.Versus.<AttachEffectType>=<格>` |
| **双弹仓空战** | 机场战机把对地 / 对空弹药分仓，并可按机型指定空战武器 | `AirCombat.Ammo`、`AirCombat.Weapon`、`AirCombat.EliteWeapon` |
| **工程师车内维修** | 运输载具里的工程师按人数、效率加快载具回血 | `EngineerRepair`、`EngineerRepair.Rate`、`EngineerRepair.Amount`、`EngineerRepair.MaxCount`、`EngineerRepair.MaxPercent` |

> 个人修改项目，与 Mental Omega、Ares、Phobos 官方无关。  
> **仓库不包含** `gamemd.exe`、`Phobos.dll`、`Ares.dll`、游戏图像或任何游戏资产；  
> 也不包含《心灵终结》的规则文件。测试与构建需要自备合法游戏文件。

## 功能文档

- [AE 射程加成](docs/range-bonus.md)
- [战机双弹仓与空战扩展](docs/jet-combat.md)
- [工程师车内维修](docs/engineer-repair.md)
- [开发与维护（hook 表、结构偏移、构建测试）](docs/development.md)

配置片段在 [`examples/`](examples/)。所有示例都只是规则片段，需要由使用者自己合入
`rulesmo2.ini`（或自己的扩展规则）；本仓库不提供完整的 `rulesmo2.ini`。

## 支持环境

当前构建按**精确构建指纹**校验宿主，版本不匹配会拒绝启用扩展：

| 宿主 | SHA-256 |
|---|---|
| `gamemd.exe`（YR 1.001） | `7cd005d263fde203d9c84548200a057a8df61d724da3c6bd1e521eeb61cd0747` |
| Phobos B48 | `517aea49a65508cc5bd5230e4d7006d5ba28280046e49892e84e3e26545a3f4f` |
| Phobos 0.5.0.0-alpha2 | `923d0f72e0149ee4196c0a79612a90877039e9bd6e2e716b6f29570ff270a5c7` |

需要与上述版本一致的 Ares 3.0、Syringe/SyringeEx、Phobos。DLL 在 Syringe 握手时校验
`gamemd.exe`，运行时再校验 Phobos 的时间戳、映像大小、CodeView GUID 和导出函数。

## 目录

```
tools_us/lock_range/
  lock_range.cpp   AE 射程加成 + 工程师车内维修
  jet_combat.cpp   战机双弹仓与空战扩展
  syringe_abi.h    Registers / Handshake 的 32 位 ABI 声明
  range_test.cpp   射程 / 工程师维修的 32 位加载回调测试
  jet_test.cpp     战机测试
  build.py         校验、编译、链接、测试与安装
docs/              三组扩展和开发维护文档
examples/          可直接参考的 INI 片段
```

## 构建与测试

构建脚本沿用原开发目录的相对结构，默认它在 `<游戏根目录>/tools_us/lock_range`。
最简单的做法是把仓库克隆到游戏根目录下：`git clone <repo-url> tools_us/lock_range`
（已有同名目录时请合并，不要覆盖你的规则）。

依赖：

- Python 3
- `pefile`、`capstone`（`python -m pip install pefile capstone`；原开发目录若有
  `.pylibs/` 也会自动加入搜索路径）
- 支持 i386 PE 的 MinGW-w64 的 `g++`/`ld`（可用 `--bin` 指定 `bin` 目录）
- Windows 10 SDK 的 x86 `kernel32.Lib`

回归需要两版 Phobos 夹具。脚本默认查找
`backups/phobos-05-20261219/B48/Phobos.dll` 和
`backups/phobos-05-20261219/alpha2/Phobos.dll`；没有时用参数指定：

```powershell
# 只校验 + 构建 + 运行 32 位测试（不写游戏根目录）
python -B tools_us/lock_range/build.py `
  --legacy D:\path\to\B48\Phobos.dll `
  --alpha2 D:\path\to\alpha2\Phobos.dll

# 测试全部通过后安装到游戏根目录的 MOLockRange.dll
python -B tools_us/lock_range/build.py --legacy ... --alpha2 ... --install
```

`build.py` 会先检查 `gamemd.exe` 与两版 Phobos 的 SHA-256、所有 hook 的原始指令与
重叠，然后编译 `lock_range.cpp` / `jet_combat.cpp`，运行测试程序，最后才替换 DLL。
测试覆盖 legacy、alpha2 以及一个“未知 Phobos 版本”的安全拒绝模式。
想使用其他编译器的目录，可加 `--bin <mingw-bin>`。

> 构建脚本从自身所在路径向上寻找 `gamemd.exe`，且测试程序会以游戏根目录为工作目录
> 读取 `gamemd.exe` 中的指令字节。所以请保持 `tools_us/lock_range` 的目录结构，
> 或在游戏根目录下创建对应结构。

## 使用方式

1. 按 `examples/` 和对应功能文档配置规则（只把需要的键加进自己的规则）。
2. 退出游戏和客户端，安装 DLL（或手动复制 `MOLockRange.dll` 到游戏根目录）。
3. 重新启动新局。**联机时所有玩家必须使用相同的 DLL 与一致的规则。**
4. 改动前备份存档与旧 DLL。移除 DLL 会同时停用三组功能。

## 状态与免责声明

- 32 位离线回归全部通过（每个功能各自有测试场景），但**未对所有真实对局、所有
  Mental Omega 子模组和联机场景完成实测**。请先在单机新局验证。
- Hook 地址与结构偏移绑定到上表的 `gamemd.exe` / Phobos 构建。更新任一引擎后，
  必须重新核对 `docs/development.md` 所列偏移与 hook 字节再构建，不能只改哈希绕过。
- 这是修改引擎行为的扩展，可能被反作弊或平台政策限制；由此产生的风险由使用者承担。

## 许可证与致谢

本仓库的代码、测试和文档以 **GPL-3.0-or-later** 发布，见 [LICENSE](LICENSE)。
选择 GPL 是为了与所依赖的 Phobos 开源项目的许可证方向保持一致。  

感谢 Phobos Developers（Phobos 源码与 YRpp 结构定义）、Ares Developers、Syringe 作者，
以及 Mental Omega 的原作者与社区提供的长期工作。本项目不包含也不重新分发他们的
游戏资产或 Phobos 二进制。
