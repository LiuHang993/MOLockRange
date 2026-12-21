# 工程师车内维修（`EngineerRepair`）

让载具像 CnC3 MARV 一样，**车内每多一名工程师就回血更快**。  
实现是 `MOLockRange.dll` 的独立键，不依赖 Phobos 新标签，也不改动原有武器/空战逻辑。

## INI 键

所有键都写在 `[TechnoType]` 段，当前示例是 `rulesmo2.ini` 的 `[MARV]`：

```ini
[MARV]
EngineerRepair=yes
EngineerRepair.Rate=15
EngineerRepair.Amount=10
EngineerRepair.MaxCount=4
EngineerRepair.MaxPercent=100
```

| 键 | 类型 | 默认 | 含义 |
|---|---|---:|---|
| `EngineerRepair` | boolean | `no` | 是否开启此载具的工程师车内维修 |
| `EngineerRepair.Rate` | 整数帧 | 30 | 每隔多少逻辑帧结算一次；`<=0` 按默认 30 处理 |
| `EngineerRepair.Amount` | 整数 HP | 20 | **每名**被计入的工程师在每次结算时回复的 HP；`<=0` 不回复 |
| `EngineerRepair.MaxCount` | 整数 | 0 | 最多计入多少名工程师；0 表示不限制 |
| `EngineerRepair.MaxPercent` | 0–100 | 100 | 自愈上限，按 `Strength` 百分比计；超出范围会被钳制 |

示例值下每名工程师约 10 HP/秒（15 帧/秒），4 名约 40 HP/秒，叠加在原有
`SelfHealing=yes` 和外部治疗/纳米回复场之上。`EngineerRepair=no` 即关闭。

> 这是通用的 `[TechnoType]` 键；示例只给 MARV 启用。未配置 `EngineerRepair=yes`
> 的单位完全不受本扩展影响，原有 `SelfHealing` 等回血逻辑照常。

## 统计规则

- 只统计**实际乘员链表**：`Passengers.FirstPassenger` → `ObjectClass.NextObject`，
  而不是相信 `NumPassengers` 计数。
- 乘员必须是 `Engineer=yes`，且其 TechnoType ID 以 `ENGINEER` 结尾（长度 8–24）。
  `ENGINEER`、`SENGINEER`、`YENGINEER`、`FENGINEER` 都符合；新增自定义工程师需
  保留这个 ID 后缀并设置 `Engineer=yes`。这是为了在读取 `Engineer` 字段前确认它是
  步兵类型，避免越界读取载具/建筑类型。
- 只数到 `MaxCount` 名；`MaxCount=0` 为不限。
- 只会在 `Unsorted::CurrentFrame % Rate == 0` 的帧尝试；未开启布尔键、没有合格
  工程师、`Amount<=0`、`MaxPercent<=0`、生命值已到上限或 `Health<=0`（不复活）时
  不改动 `Health`。
- 单次回复 `Amount × 工程师数`，但不会超过 `floor(Strength × MaxPercent / 100)`；
  用 32 位安全运算防止溢出。
- 没有每单位计时器、没有存档字段；离开载具后下一次结算立即不再计入。
- 例：`[MARV]` 的 4 个乘员位被 `InitialPayload` 的 `KNIGHT,RAIL` 各 2 名占满，
  要实测工程师上车，必须**先卸下一名初始乘员**。

## 实现

代码：`tools_us/lock_range/lock_range.cpp` 的 `repairEngineers()`、
`EngineerRepairTick()`。

- Hook：`gamemd 0x6F9E55`，5 字节，原指令 `56 8b f1 33 ed`
  （`push esi; mov esi,ecx; xor ebp,ebp`），回调返回 0 让 Syringe 重放原指令。
- 该位置在 `TechnoClass::AI` 入口 `0x6F9E50` 之后。Phobos 在 `0x6F9E50` 的
  `TechnoClass_AI` hook 正好占 5 字节（到 `0x6F9E55` 为止），不重叠；回调每个
  TechnoClass AI tick 运行一次，入口 ECX 仍为 `TechnoClass*`。
- `build.py` 的 `SITES` 已加入 `0x6f9e55: "568bf133ed"`，构建时与其他 DLL 的
  `.syhks00`/`.inj` 记录一起做重叠检查。
- TechnoType 路径与射程扩展一致：`TechnoExt` → `TypeExtData` → `OwnerObject`
  (`+0x04`)；section ID 在 `type+0x24`。
- 系统接口：`CCINIClass::ReadBool`（`0x5295F0`）读布尔键、`ReadInteger`
  （`0x5276D0`）读整数键；`INI_Rules` 指针在 `0x887048`。

### 固定偏移（YRpp，32 位）

| 项目 | 偏移 |
|---|---:|
| `ObjectClass::Health` | `0x6C` |
| `ObjectClass::NextObject` | `0x30` |
| `TechnoClass::Passengers.NumPassengers` | `0x114` |
| `TechnoClass::Passengers.FirstPassenger` | `0x118` |
| `TechnoTypeClass::Strength` | `0xA0` |
| `InfantryTypeClass::Engineer` | `0xEC3` |
| `Unsorted::CurrentFrame`（绝对地址 `0xA8ED84`） | 模块基址 + `0x68ED84` |
| `CCINIClass::ReadBool` | 模块基址 + `0x1295F0` |
| `CCINIClass::ReadInteger` | 模块基址 + `0x1276D0` |
| `CCINIClass::INI_Rules` 指针 | 模块基址 + `0x487048` |
| `TechnoExt` / `TypeExtData` 偏移 | B48: `0x34C` / `0x0C`；alpha2: `0x18` / `0x18` |

偏移来自 Phobos 维护的 YRpp 头文件（`TechnoClass.h`、`FootClass.h`、
`TechnoTypeClass.h`、`InfantryTypeClass.h`、`ObjectClass.h`、`Unsorted.h`、
`CCINIClass.h`）。两版 `TechnoExt`/`TypeExtData` 布局由 `build.py` 的 `Layout`
表选择，并分别在 `range_test.cpp` 中测试。

## 测试

`range_test.cpp` 的 `engineerTests` 覆盖：

- 1 名工程师、结算帧与错帧（`Rate` 节拍）；
- 2 名工程师叠加、`MaxCount` 封顶；
- `MaxPercent` 上限与不会过量回复；
- 布尔键关闭、非工程师、`Engineer=no`、无乘员、`Health=0`；
- `Amount=0`、`Rate<=0` 回退默认 30 帧。

测试用 mock 的 `CCINIClass::ReadBool`（`.mockbool`，地址 `0x5295F0`）与
`ReadInteger`，并设定 `Unsorted::CurrentFrame` 的模拟值。

## 已知限制

- `EngineerRepair` 只读规则表，不会动态增加/移除已创建单位的类型级配置；开关是
  整类单位共用的。
- 不区分工程师额外类型，也不消耗工程师；工程师作为普通乘员留在车内，可继续
  上下车。
- 未对真实对局、联机同步和所有装载顺序做实机验证；请先在单机新局测试。
- 修改 `TechnoClass::AI` 上下文或任何上表偏移都需要重新构建并更新测试。
