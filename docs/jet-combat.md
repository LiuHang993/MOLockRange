# 战机双弹仓与空战扩展

`jet_combat.cpp` 为机场战机加入独立的对空弹药仓、第三槽空战武器、双弹药格显示及
相应的返航/补给逻辑。核心状态只保存在飞机对象本身（不写独立存档块），读档时在第一次
模拟更新里按武器注册表重新绑定；不配置 `AirCombat.Ammo` 的飞机保持原版行为。

## 规则键

```ini
[BEAG]
Ammo=3
AirCombat.Ammo=2
AirCombat.Weapon=BlackEagleAAMissile
AirCombat.EliteWeapon=BlackEagleAAMissileE
```

| 键 | 说明 |
|---|---|
| `AirCombat.Ammo` | 单机**空空**容量，1–255，且必须小于总 `Ammo`。同时设置 `Ammo` 为对地+对空总容量。未设置/非法时不启用双仓 |
| `AirCombat.Weapon` | 普通级空战武器 ID，在 `[WeaponTypes]` 中查表；省略或无效时回退 `JetInterceptMissile` |
| `AirCombat.EliteWeapon` | 精英级空战武器 ID；省略或无效时使用普通级空战武器 |

`Ammo` 是两库总容量，对地容量 = `Ammo - AirCombat.Ammo`。三号槽会在
`JetCreated`/`JetLoaded` 初始化时由扩展写入，因此要按机型定制空战武器，应写
`AirCombat.Weapon` / `AirCombat.EliteWeapon`，只写 `Weapon3=` 不够。

### 使用第三武器槽的前提

使用本扩展注入第三槽的机型需要：

- `WeaponCount=3`；
- `MultiWeapon=yes`（Phobos 多武器）并建议 `MultiWeapon.SelectCount=2`；
- `Weapon1=` / `EliteWeapon1=`（有副武器再写 `Weapon2=` / `EliteWeapon2=`）。

原因是 Phobos `MultiWeapon=yes` 会清空原 `Primary`/`Secondary` 槽并从 `WeaponN`
重读；只写 `Primary=` 再加 `MultiWeapon=yes` 会失去攻击光标。原版选武的机型
（没有 `MultiWeapon`）不在这个注意事项内。`AirCombat.Weapon` 名称无效时回退
`JetInterceptMissile`，它必须存在于你的 `rules` 中。

## 行为

- **分仓**：对空目标使用第三槽空战武器并扣空空仓；地面目标沿用原主/副武器和
  对地仓。两库互不挤占。未启用双仓或没有空战需求的飞机继续走原生逻辑。
- **显示**：在原生弹药格位置分别绘制两组 pips，左边对地、右边对空，中间留一个
  格距；实弹/空槽使用原版弹药图标帧。大弹仓按比例绘制。该机需要启用原生弹药
  显示（`PipScale=Ammo`）。
- **耗尽与返航**：空空仓打空时，攻击、区域警戒、路径点移动任务即使已经没有目标
  也会由 `JetTick` 触发返航；返航途中不会因为对地弹仍有剩余而继续接战或飞出地图。
  玩家重新下达对地命令可以正常使用对地仓。只有机场把总弹量补满后才清除返航位。
- **机场补给**：机场每次装填按两个仓各自的剩余空间分别 +1（总计可一共 +2），
  机场原有“总弹量是否装满”的逻辑保留。另兼容 Ares/Phobos 的通用装弹计时器每轮
  实际增加多发的配置。
- **按机型武器**：`AirCombat.Weapon` 对普通级、`AirCombat.EliteWeapon` 对精英级
  生效，按 `[WeaponTypes]` 注册表找武器；普通与精英可不同。
- **区域警戒**：进入 `Mission_AreaGuard (11)` 的飞机会扩大对地/对空候选的威胁
  类型搜索，包括无武装建筑等；仍遵守探测、敌我、武器射程与弹药仓过滤，返航位
  存在时不再挑选新目标。
- **延迟扣弹 / 第二发**：对 `Burst` 齐射保留原延迟，并在 Phobos 第二轮齐射处补记
  一次扣弹，避免少扣或双扣。区域警戒对候选目标的弹药过滤按目标是否离地判断。
- **STORM 对空激光起点**：`JetLaserOrigin` 在 `TechnoClass::LaserZap` 已解析出世界
  坐标的位置把第三槽激光起点设为飞机当前世界坐标，修复激光从上方发出的情况。
- **联机校验**：`JetChecksum` 把空空余量与上次攻击类型并入飞机同步校验。

## 相关 hook

`JetCreated`、`JetLoaded`、`JetTick`、`JetReload`、`JetDockReload`、`JetDrawAmmo`、
`JetAttack`、`JetPatrol`、`JetSelect`、`JetCanFire`、`JetPatrolThreats`、
`JetPatrolCandidate`、`JetPatrolBuildings`、`JetChecksum`、`JetFollowupShot`、
`JetLaserOrigin`、`JetPlanNext`。地址和原始指令见 `tools_us/lock_range/build.py`
的 `SITES`；hook 的上下文、分支和已知限制在源码注释里。

扩展在 AircraftClass 的 3 个对齐字节保存每机状态：空空容量 `0x6CB`、空空余量
`0x6D6`、状态/上次攻击类型 `0x6D7`。这三个字节在游戏保存的 `0x6D8` 对象映像内，
所以需要随版本一起校验对象大小和字段布局。

## 测试

`jet_test.cpp` 与原 `range_test.cpp` 一起在 32 位进程中加载真实的 `MOLockRange.dll`
并调用回调，覆盖：

- 两库容量边界、`AirCombat.Ammo` 非法时保持原版；
- 普通/精英按机型武器、无效名称回退、未列出机型；
- 先对空再对地、清空对地后拦截、切换目标/任务时的延迟扣弹；
- 停机坪目标、只剩一个空位时的补给归属、通用装弹计时器；
- 区域警戒的新增目标类型、空仓/返航位过滤、`JetPlanNext` 返航锁；
- `Fighter` 开火后的 Phobos 射击间隔、空弹后无目标的 `JetTick` 主动返航；
- 双仓 HUD 的帧/位置/库存、读档重绑定、同步校验。

改动这个扩展前请先读 `docs/development.md` 中的版本/偏移和构建注意事项。
所有回归都是离线测试；未对所有真实对局与联机状态验证。
