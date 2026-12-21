# AE 射程加成

## 用法

在**攻击单位**（`[TechnoType]`）的规则段里写：

```ini
[BASS]
RangeBonus.Versus.USDataLockAE=2
```

含义：当 `BASS` 攻击一个带有 `USDataLockAE` 这个 Phobos `AttachEffect` 的敌人时，
这次交战的射程增加 2 格。`USDataLockAE` 只是一个示例名称，可换成任意已注册的
`AttachEffectType`；同一个单位可以写多行对应不同 AE，也可以写多行同一个 AE 的
最大格数只取一次（不会叠加）。

- 值是整数格数；`0` 或缺省即为不生效。
- 加成只作用在武器**已有的正射程**上；不会修改最小射程、视野和伤害。
- 取当前仍满足条件的所有 AE 中的**最大值**；重复的同一 AE 不会重复加成。
- 普通/精英武器共用所属单位的这一组键。

## 判定条件

一次攻击／接近／选择开火位置时，按当前目标重新计算：

1. 目标存在且是开火方的敌人。
2. 目标的 Phobos 效果列表里存在对应 AE，且该 AE 仍生效（持续时间、移除标志都正常）。
3. 该 AE 的**发布方**与开火方属于同一阵营或盟友（`allied`），且发布方与目标敌对。
   由敌人自己或第三方施加的 AE 不计入。
4. 命中多个符合条件的效果时取最大值。切换目标后重新判定。
5. AE 从 Phobos 的 `TechnoExt` 效果列表读取；加成前的“正射程”由游戏/Phobos 的
   原逻辑返回。

## 游戏入口

| 回调 | 地址 | 作用 |
|---|---:|---|
| `LockRangeTarget` | `0x6F72E3` | 对本次候选目标计算最大开火距离 |
| `LockRangeGroundApproach` | `0x4D56E6` | 步兵／车辆接近当前目标时，按加成后的射程寻找位置 |
| `LockRangeAirPosition` | `0x419808` | 飞机选择对指定目标的射击位置 |
| `LockRangeAirApproach` | `0x418131` | 飞机原距离检查未通过时，把加成计入 Phobos 修正后的射程 |
| `LockRangeAirTiming` | `0x418BAE` | 飞机攻击任务按当前目标的有效射程计算时序 |

每格是 256 个引擎距离单位。飞机接近分支会保留原有参数帧并调用两版 Phobos 都导出的
`AircraftClass_MissionAttack_WeaponRangeCheck2`，以便保留 Phobos 的射程倍率。
代码按现有射程的正负和 `INT_MAX` 做溢出保护。

读取规则的方式是游戏已加载的 `CCINIClass::INI_Rules`（包含后加载的
`rulesmo2.ini` 等覆盖），节名取开火单位的 TechnoType ID。扩展同时使用 B48 和
0.5-alpha2 两种 Phobos 下的 `TechnoExt`/`TypeExtData`/效果列表布局；具体偏移见
[development.md](development.md)。

## 测试

`range_test.cpp` 在两种 Phobos 布局下测试：

- 单位段未配置、配置为 0、多个 AE 取最大；
- 发布方为友军、盟友、敌人、第三方的差别；
- 过期、丢弃标志、非活动效果；
- 切换目标与不同单位的格数；
- 地面/飞机的射程边界，以及调用真实 Phobos 距离检查回调的分支；
- 溢出与无效距离保护。
