# GoldRush Fast 策略技术交接与决策记录

> 状态：**归档 / 当前分支已放弃**  
> 整理日期：2026-08-15  
> 适用对象：后续重新设计策略、复用局部模块或审计历史方案的开发者  
> 重要结论：fast v0.2 是冻结实验候选，不是已通过审查的正式版本，也没有官方服务器胜率证据。

## 1. 文档目的与证据规则

本文集中保存当前分支中与 GoldRush fast 策略有关的技术思路、决策方式、权重、设计动机、
实现偏差、性能调查、已否决方案和未来优化方向。放弃当前分支不等于这些经验全部无效；后续
实现应重新验证这些结论，而不是直接继承当前代码和权重。

本文使用四类标记：

- **实现事实**：可以直接从当前 `C++-rule/player.cpp` 或测试中确认。
- **原始意图**：来自 v0.2 设计规格和实施计划。
- **工程解释**：根据权重尺度和上下文作出的解释；原记录没有证明它是唯一理由。
- **已知缺陷**：独立审查或性能调查已经指出的问题。

权威优先级为：当前源码 > 独立审查 > 任务报告 > 设计规格 > 本文工程解释。设计稿与实现冲突时，
本文明确写出差异，不把未实现设计包装成现状。

## 2. 归档身份

当前工作树基于 `master` 的 `36ba2f5`，fast v0.2 源码尚未形成正式提交。归档时的身份如下：

| 对象 | SHA-256 / 状态 |
|---|---|
| `C++-rule/player.cpp` | `75db47a4b13781a1e77c76893c185b35be0ae8fbab5fdb66ee8c50c019f35327` |
| `C++-rule/tests/test_player.cpp` | `841b752d1db2b2b6f9706605b67d65146e8f85ef4ce7d40d3bdd954818b0c1a5` |
| `C++-rule/Makefile` | `33cebeaf2e3cd04d635662b75e8b9ca65de21f6ce5812cf01df74d1014ee597e` |
| `releases/v0.2/player-fast.so` | `c6cd773cd3eb664d5b8dfd60be6b7df27f4c039f6bf0274a7d259d2334cb060e` |
| fast v0.2 审查 | 0 Critical、5 Important、1 Minor，结论为 changes requested |
| balanced v0.2 | 未开始实现 |

冻结的 fast v0.2 `.so` 为 36,632 字节 Linux ELF64 x86-64，只导出 `moveDecision`，由
Ubuntu 24.04 / GCC 13.3.0 本地构建。它没有在竞赛服务器或网页上验证，不能据此声称胜率提升。

## 3. 不可改变的比赛与工程约束

| 约束 | 决策含义 |
|---|---|
| 地图固定为 17x17 | 所有地图、队列、位图和状态都可使用固定容量数组 |
| 每回合两角色共享 6 步 | 输出不是两条独立六步路线，而是一个 `k + order` 联合计划 |
| `k` 范围 0..6 | 必须允许 `0+6`、`1+5`、...、`6+0` 动态分配 |
| 两种执行顺序 | 先手完整执行后再执行后手，腾空格语义取决于顺序 |
| 未知格可探索 | 只有已观察墙是硬阻挡，不能把模板中的隐藏墙提前当事实 |
| ABI 固定 | `GameInput=1444`、`GameOutput=36`，只导出 C 符号 `moveDecision` |
| 提交小于 16 MB | 当前算法优先固定数组、无运行时依赖扩张 |
| 决策热路径受限 | 无堆分配、异常、随机数、线程、日志和文件 I/O |
| 状态跨回合存在 | `round==0` 或 round 回退必须完整、确定性重置 |
| 离线回放不等于胜率 | 离线工具只能验证 ABI、语义和行为形状，官方对局才是胜率证据 |

最重要的行为原则是：**计划必须在被选中时已经合法**。不能先选一个高分碰撞计划，再把碰撞动作
改成 `STAY`。这种修复会浪费共享步数，而且后续动作是在错误前提下生成的。

## 4. 证据如何推动 v0.2

`aitreelog/v0/testlog/` 六份日志按文件内容重新分类后，实际样本为：balanced 4 场，地图
1/2/2/3，1 胜 3 负，金币 6374:6620；fast 2 场，地图 2/3，0 胜 2 负，金币
1264:3264。`v01fastbo1.log` 实际是 balanced/map 3，因此 fast 没有 map 1 样本。

v0.1 fast 的结构性问题：

1. 固定 `k=3`，无论一方被困或另一方收益多高，仍机械分成 `3+3`。
2. 两角色分别逐步贪心，生成路线时忽略队友，之后才比较顺序或修复碰撞。
3. 绝对中心/区域位置会被逐步重复奖励，移动本身可能盖过真实增量收益。
4. 没有最近端点和停滞记忆，map 3 出现过单角色连续 145 回合两点循环。
5. map 2 出现过 18 回合双角色终点不变；旧测试只保证输出范围合法，抓不到“合法但没用”。

因此 v0.2 fast 的核心目标不是简单调权重，而是改变决策结构：从两个独立局部动作选择器，改成
一个有界、确定、精确模拟六步语义的联合计划器。

## 5. 决策优先级

当前设计隐含的决策优先级如下：

1. **合法性优先**：墙、当前队友占位和当前可见敌人违反时直接淘汰候选。
2. **实际净金币优先**：拾币减炸弹/NPC 损失是评分主项。
3. **联合可执行性优先于单路线表面分数**：`k`、`order`、共享金币和占位必须一起模拟。
4. **增量信息与目标进展次之**：探索和距离只用于塑形，不应压过明显金币差。
5. **循环惩罚只针对无收益移动**：有效重复拾币和真实探索不能被机械防循环规则误杀。

这个优先级比具体数值更值得保留。后续即使重写全部权重，也应先维持这个层级，再用测试和实测
校准层内比例。

## 6. 领域术语

| 术语 | 本文定义 |
|---|---|
| 目标 `Target` | 一个候选终点及其类型，不等于最终执行计划 |
| 距离场 `DistanceField` | 从一个目标反向 BFS 得到的 289 格精确已知墙距离 |
| 路线宏 `Route` | 某角色面向某目标生成的唯一确定性六步动作模板 |
| 前缀 `Prefix` | 路线宏前 0..6 步之一，用来适配不同 `k` |
| 调度 `Schedule` | 一个 `k` 与一个 canonical `order` 的组合 |
| 联合计划 `FastPlan` | 两目标、两个路线前缀和一个调度的完整候选 |
| 转移语义 | 一步移动对位置、共享金币、炸弹、NPC 和合法性的精确影响 |
| 进展 `progress` | 路线起点到目标距离减去前缀终点到目标距离 |
| 新视野 `new_view` | 两个最终 5x5 未知视野的并集近似，不是沿途可见格 |
| 停滞 `stagnant` | 位置未变且持币未增加的连续回合状态 |
| 无收益计划 | 无拾币、无最终新视野且总目标进展不为正的联合计划 |

## 7. 架构与数据流

对外唯一接口是：

```cpp
extern "C" GameOutput moveDecision(const GameInput* input);
```

这是一个较深的模块接口：调用方只提供官方输入并接收 36 字节输出；地图记忆、目标提取、寻路、
联合模拟、评分、确定性 tie-break 和兜底全部隐藏在实现内部。

```text
GameInput
  -> Runtime::observe
  -> buildTargets (K <= 8)
  -> buildDistanceField (每目标一个)
  -> buildRoute (2 * K 条路线宏)
  -> target0 * target1 * 12 个 canonical schedule
  -> evaluateFastPlan (每个最多精确模拟 6 个动作)
  -> betterFastPlan
  -> GameOutput(actions[6], k, order, vp=0)
```

内部各模块的接口和责任：

| 模块 | 输入 | 输出/责任 |
|---|---|---|
| `Runtime::observe` | 当前 `GameInput` | 累积地图、内容、敌人/NPC、端点与停滞状态 |
| `buildTargets` | 当前输入和 Runtime | 最多 8 个目标 |
| `buildDistanceField` | 单目标 | 289 字节反向 BFS 距离 |
| `buildRoute` | 角色、目标、距离场 | 一条六步路线及所有前缀摘要 |
| `evaluateFastPlan` | 两路线前缀、`k`、`order` | 合法性、精确经济结果和最终分数 |
| `betterFastPlan` | 当前候选与最优候选 | 确定性选择，不重新模拟 |

当前代码把这些模块都放在一个 `player.cpp` 匿名命名空间中，便于只导出 `moveDecision`，但也造成
`fastDecision` 内联后代码体积、栈帧和 I-cache 压力较大。后续重写可以保留一个外部接口，同时
在实现内部把“状态观测、目标、路线、精确转移、评分”分成可独立差分测试的内部模块。

## 8. 持久状态与地图模型

`Runtime` 约 252,292 字节，大部分是三张地图的全源最短距离：

```text
distances[3][289][289] : uint8_t，约 250 KiB
terrain[17][17]        : -1 未知，0 可走，1 墙
content[17][17]        : 最近可见格内容
last_seen[17][17]      : 最近观察轮次
recent_positions[2][8]: 两角色最近 8 个真实输入端点
```

状态决策：

- `round==0` 或 `round<last_round` 时调用 `reset()`，清空所有可变状态，但不重建静态距离表。
- 第一次看到某格时递增 `known_cells`，之后只更新地形、内容和观察时间。
- 每次可见墙/非墙都会排除不匹配的公测模板，但 `known_cells==289` 且唯一匹配前不启用模板身份。
- 未识别地图上的 `Runtime::distance` 使用乐观曼哈顿距离；路线自己的距离场仍执行在线 BFS。
- 记忆金币只保留两轮：年龄 0 用原值，年龄 1 约减半，年龄 2 约减为三分之一。

几个容易误读的字段：

| 字段 | 当前 fast 中的实际作用 |
|---|---|
| `last_enemy/enemy_seen` | 被记录，但 fast 最终评分没有使用最近敌人 ETA |
| `last_npc/npc_seen` | 只在 `npc_seen==当前轮` 时计入 fast 风险 |
| `last_target` | 每轮写入，但当前 fast 没有用它做目标延续奖励 |
| `spawn` | 共享 Runtime 保存，fast 目标/评分路径未使用 |
| `bought_vision` | balanced 使用；fast 固定 `vp=0`，因此未使用 |

设计上坚持“模板不能泄露迷雾墙”。即使若干已见格与某模板吻合，隐藏墙仍不能成为合法性约束。
这个原则应保留，因为它同时支持未知地图和官方规则中的可探索迷雾。

## 9. 目标池及初筛权重

最多 8 个目标：4 Gold + 2 Frontier + 1 Region + 1 Hold。

### 9.1 金币目标

实现公式：

```text
pickup = ceil(0.65 * visible_or_recent_gold)
distance = min(distance(unit0, cell), distance(unit1, cell))
target_base = pickup * 16 - distance * 5
```

只保留 `target_base` 最高的 4 个金币格。这里的 `target_base` 只决定目标是否进入池；最终联合评分
仍由精确模拟得到的拾币量决定，不会再直接加这个 base。

权重解释：

- **原始意图**：先选高价值且至少有一名角色能较快到达的金币。
- **工程解释**：一个预计金币单位值 16，一步距离成本 5，初筛中约 3 个金币可抵 10 步距离。
- **注意**：距离取两角色最小值，只解决“这个目标值得进入公共池”，不代表目标已分配给某角色。
- **风险**：最近金币只有简单时间折损，没有建模别人已经拾取、敌人 ETA 或生成规律。

### 9.2 探索前沿

前沿只从已经确认可走的格子中选，终点周围 5x5 至少有一个未知格：

```text
frontier_base = unknown_5x5_count * 18 - unit_distance * 3
```

先按 unit0 选一个，再按 unit1 选第二个；第二个与第一个曼哈顿距离小于 5 时跳过。最多 2 个。

权重解释：

- **原始意图**：把两个角色引向空间分离的迷雾边界，避免重复视野。
- **工程解释**：一个未知格的初筛价值 18，相当于 6 步距离成本，明显偏向信息覆盖。
- **注意**：这是目标池初筛，不是最终每格价值；最终新视野只有 3..12 分/格。
- **风险**：每轮最多两次全图扫描，每候选再扫 25 格，是当前 target 阶段主要成本。

### 9.3 区域/巡环目标

有快照时先选：

```text
remaining = gold_remaining + gold_generated - gold_collected
region_rank = remaining - occupants * 4
region_base = region_rank / 8
```

然后在该区域内选最接近当前巡环锚点的非已知墙格。没有快照时，区域约束取消，使用 base=4，
巡环锚点按 `((round >> 3) & 3)` 每 8 回合在 `(4,4)`、`(4,12)`、`(12,12)`、`(12,4)`
之间旋转。

权重解释：

- **原始意图**：快照只提供弱全局引导，不应压过直接可见金币。
- **工程解释**：占用者每人减 4，用于避开拥挤区域；除以 8 将区域统计缩到塑形量级。
- **已知缺陷**：最终评分无条件给两个被选 Region 目标加 base，即使该角色分到 0 步或没有接近目标。
- **已知缺陷**：同一个 Region 目标可被加两次，只用 `-45` 同目标惩罚抵消，尺度并不安全。

### 9.4 Hold

`Hold` 的路线全部为 `STAY`，base=0。它提供主动等待能力，也让某角色可以通过 `k=0/6`
完全不获得动作。它不是异常兜底，而是正常目标池的一部分。

## 10. 距离场与确定性路线宏

每个非 Hold 目标从目标格反向 BFS：

- 队列固定 289 个 cell id。
- 已知墙和越界阻挡。
- 未知格按可走处理。
- 每格距离为 `uint8_t`，`0xff` 表示不可达。

每个“角色 × 目标”只生成一条六步路线。未使用 beam，也不枚举 `5^6` 动作序列。

### 10.1 朝目标前进

在距离未归零时，只考虑让距离严格下降的方向。并列方向使用：

```text
candidate_tie = -recentEndpointPenalty(next) * 4
if same_direction: candidate_tie += 2
```

`recentEndpointPenalty` 每命中最近 8 个端点一次就增加 3，因此路线 tie 中一次历史重复实际贡献
`-12`。这不是最终计划分数，只影响确定性路线选择。

### 10.2 到达后的安全延续

到达 Frontier/Region 后，不直接把剩余动作全部填 STAY，而是调用 `safeContinuation`：

```text
score = unknown_5x5(next) * 12
      - recentEndpointPenalty(next) * 5
      + 7  (继续同方向)
      - 9  (立即反向)
```

这用于避免“到目标后浪费后半段动作”。若四个方向都被已知墙或当前可见敌人阻挡，才选择 STAY。
队友占位不在单路线阶段处理，而在联合模拟时精确淘汰。

### 10.3 金币再进入

Gold 路线到达金币后允许安全离开再进入，以利用每次进入拾取当前剩余金币 `ceil(65%)` 的规则。
路线宏只提供有限次数的离开/回返形状；最终是否有利由共享剩余金币模拟决定。不能用通用“禁止回头”
规则破坏这种真实收益循环。

### 10.4 路线前缀摘要

每条 `Route` 保存 0..6 长度的：终点、目标进展、最终未知视野、最近端点重复、反向次数、STAY
次数、逐步 cell、炸弹 flag 和当前轮 NPC 数。这样同一条路线可用于全部 `k`，不必重新寻路。

## 11. 联合枚举与 canonical 调度

fast 枚举：

```text
left_target * right_target * k * order
```

实际 canonical 调度为 12 个：

| `k` | 分配 | 测试顺序 |
|---:|---|---|
| 0 | unit0 0 步，unit1 6 步 | 只测 order=1 |
| 1..5 | 两边都有动作 | order=0 和 order=1 |
| 6 | unit0 6 步，unit1 0 步 | 只测 order=0 |

K=8 时实际最多 `8*8*12=768` 个联合计划。早期规格写过 `8*8*7*2=896`，那是未消除
`k=0/6` 重复顺序的粗上界；当前实现上界是 768。

动态 `k` 是 v0.2 最重要的结构变化。被困角色可以得到 0 步，高收益角色可以得到 5 或 6 步；
不再依靠固定 3+3 后局部补救。

## 12. 精确六步转移语义

每个候选严格按照 `order`：先让一个角色执行它的完整前缀，再执行另一个角色。模拟状态包括：

```text
positions[2]
carried_gold[2]
touched_coin_cells -> shared residual gold
triggered_bomb_cells
pickup, loss, non_stay
```

### 12.1 合法性

非 STAY 动作走入以下位置时，整个候选立即无效：

- 越界或累计已知墙。
- 当前可见敌人位置。
- 另一己方角色在该执行时刻的当前位置。

因此腾空格自然正确：若先手已离开，后手可以进入原格；若顺序相反仍被占用，该候选无效。
fast 不调用 balanced 的 `legalizeJoint()`，赢家路线会原样写入输出。

### 12.2 共享金币

每次非 STAY 进入一个金币格：

```text
taken = ceil(0.65 * residual)
residual -= taken
carried[unit] += taken
pickup += taken
```

两角色访问同一格时使用同一个 residual；同一角色离开再进入也继续使用递减后的 residual。最多六个动作，
所以当前实现用长度 6 的小数组线性查找 touched cell，保持固定容量。

### 12.3 炸弹和 NPC

拾币之后才计算损失：

```text
bomb loss = ceil(0.10 * carried)
3+ NPC loss = ceil(0.05 * carried)
```

同一个当前可见炸弹格在一个候选中只触发一次。NPC 只使用本轮可见且 ID 能正确映射的记录。
最近轮 NPC 不会被预测到当前位置，隐藏炸弹也不会从旧内容推断。

## 13. 最终评分与权重解释

当前实现的主公式：

```text
score = 64 * (pickup - loss)
      + 10 * (progress0 + progress1)
      + 3 * exploration_factor * new_view
      - 2 * view_overlap
      + region_bonus
      - coordination_penalties
      - gated_no_gain_penalties

exploration_factor = min(4, 1 + max(stagnant_rounds[0], stagnant_rounds[1]))
```

### 13.1 权重总表

| 项目 | 实现权重 | 设计作用 | 尺度解释与风险 |
|---|---:|---|---|
| 实际净金币 | `*64` | 主目标 | 1 金币约等于 6.4 个距离进展，确保金币通常压过塑形项 |
| 目标距离进展 | `*10` | 奖励接近目标 | 六步最大常规贡献约 60，不足以压过 1 个净金币太多 |
| 最终新视野 | `*3*factor` | 探索迷雾 | 每格 3..12；停滞时最多放大 4 倍 |
| 视野重叠 | `-2/格` | 鼓励分散 | `new_view` 已是并集，再额外惩罚重复覆盖 |
| 同一非 Gold/Hold 目标 | `-45` | 防止抢同一前沿/区域 | 小于 1 金币权重，真实收益可覆盖它 |
| 最终距离不超过 1 | `-12` | 降低队友拥挤 | 轻量塑形，不应改变明显收益决定 |
| 无收益立即反向 | `-28/次` | 抑制局部折返 | 约 0.44 金币；只在无收益 gate 内生效 |
| 无收益 STAY | `-4/次` | 避免无故罚站 | 很轻，保留主动安全等待 |
| 回到两轮前端点 | `-90/角色` | 强力阻止 A-B-A | 约 1.4 金币；真实拾币会关闭该 gate |
| 最近端点重复 | `-8*penalty` | 抑制短周期 | penalty 每命中一次为 3，即实际 `-24/次` |
| Region base | 直接加 | 快照/巡环弱引导 | 当前无执行 gate，是最危险的评分偏差 |

`64` 是固定点主锚，而不是由统计拟合得到的最优参数。原始任务报告只记录“净金币每单位 64，其他
项较小”。因此后续调权重必须视为新行为设计，并用独立场景和官方样本验证，不能把这些数字当作
理论最优解。

### 13.2 无收益 gate

高循环惩罚只在以下条件同时成立时启用：

```text
pickup == 0
new_view == 0
progress0 + progress1 <= 0
```

原意是保护“离开金币再进入”以及真实探索。但实现按联合计划 gate：一个角色拾币或前进，会让另一个
角色的无收益循环也免罚。这是独立审查的 Important 缺陷，应改为按角色判断收益，同时仍共享金币状态。

另一个边缘问题是 gate 只检查 pickup，不检查 `pickup-loss`。即使拾币后净亏损，循环惩罚仍可能被关闭。

### 13.3 Tie-break

分数相同后依次比较：

```text
pickup 更多者优先
non-STAY 更多者优先
仍相同则保留先枚举到的候选
```

这保证字节级确定性，但“更多移动优先”会在循环惩罚漏判时放大无收益移动。后续若改变枚举顺序、剪枝
或数据布局，必须比较完整 36 字节 `GameOutput`，避免无意改变 tie-break。

## 14. 输出、VP 与兜底

赢家输出方式：

```text
actions[0..k-1] = unit0 路线前缀
actions[k..5]   = unit1 路线前缀
order           = 联合模拟选择的顺序
vp              = 0
```

fast 固定不买视野。理由是保持低延迟和避免没有在线证据的终局费用决策；不是已经证明 VP 永远无收益。

存在两个兜底：

| 场景 | 输出 |
|---|---|
| `input==nullptr` 或 `round<0` | 全 STAY，`k=3, order=0, vp=0` |
| 有效输入但己方位置非法，或无候选存活 | 全 STAY，`k=0, order=1, vp=0` |

任务报告曾笼统写成 fast 总是 `k=0,order=1` 兜底，独立审查将这个差异列为 Minor。官方正常调用不应
触发外层非法输入兜底，但文档和测试仍应准确。

## 15. 性能模型与实测结论

### 15.1 固定内存

| 对象 | 大小/上界 |
|---|---:|
| `Runtime` | 252,292 字节 |
| `Route` | 244 字节 |
| `routes[2][8]` | 3,904 字节 |
| 8 个 DistanceField | 2,312 字节 |
| MinGW `fastDecision` 栈帧 | 约 7,992 字节 |
| fast 函数机器码 | 约 25,264 字节 |

### 15.2 K7 分阶段测量

Windows/MinGW 固定热夹具、588 个计划：

| 阶段 | median | P90 | median 占比 |
|---|---:|---:|---:|
| observe | 0.187us | 0.203us | 0.7% |
| buildTargets | 1.875us | 1.875us | 6.6% |
| 全部 BFS | 7.812us | 8.000us | 27.4% |
| 14 条 route | 2.687us | 2.687us | 9.4% |
| 588 计划枚举 | 16.000us | 17.000us | 56.0% |
| 端到端 batch | 28.630us | 28.960us | - |

K8 固定热输入中，BFS 约 9us、16 条 route 约 3.125us、768 个计划约 22us，端到端
P90 约 36.4-37.33us。500-round 动态压力序列的 P90 为 46-47us。压力序列不是胜率证据，
但说明 target 数量和状态变化必须随性能结果一起报告。

### 15.3 结论

- 当前主要热点是联合枚举，其次是 BFS，不是 ABI 包装或 observe。
- `-O3 -march=native -flto` 在当前 MinGW 主机没有收益，不能靠 flags 替代算法优化。
- MinGW `gprof` 没有产生有效样本；中文路径导致 PGO profile 文件匹配失败，相关结果不算证据。
- 代表性完整决策 P90 约 29..47us；外部约 200ns 数字与当前语义合同不相容。
- 200ns 在 2.4GHz 约 480 cycles，连密集 observe 的实测约 0.36us 都已超过它。

合理的阶段目标是：先用 portable C++ 达到稳定 `<10us`，再根据服务器 profile 尝试 `<1us` steady
P90。200ns 只能作为需要澄清测量口径的外部参考，不能驱动削弱行为门禁。

## 16. 测试策略、已有证据和测试缺口

### 16.1 七个 fast 行为场景

| 场景 | 试图证明的合同 |
|---|---|
| 被困角色让步 | 高收益同伴至少获得 5 个真实动作，允许 `k=0/6` |
| 联合碰撞 | 输出不能依靠选择后的 STAY 修复 |
| 空图循环 | 不持续无收益 A-B-A |
| 危险出口 | 高持币角色允许等待，安全同伴获得路线 |
| 双金币 | 两角色分工并拾取 |
| 腾空格 | 正确选择 order，后手进入先手离开的格 |
| 金币再进入 | 有真实重复拾币时允许离开再回到金币格 |

测试还覆盖累计 289 格地图识别、round 0/回退重置、未知地图安全、字节确定性、共享金币、边界输入、
500-round fuzz 和 100,000 次基准。任务实现采用了先 RED 后 GREEN 的流程；v0.1 明确失败的行为包括
动态分配、危险等待、空图循环和腾空格顺序。

### 16.2 独立审查指出的测试缺口

1. 碰撞 fixture 在 v0.1 也能通过，没有真正检测“事后修复”这一旧缺陷。
2. 危险出口把炸弹和 3 NPC 放在同一格，是不可能的官方状态，无法分别证明两个风险模型。
3. 双金币使用两个不同金币格，不能捕获两角色对同一残余金币的重复计算。
4. 500-round fuzz 只检查 ABI 范围，没有用官方模拟器验证墙、队友和可见敌人拒绝。
5. 缺少每角色混合场景：一方真实收益、另一方无收益循环。

所以“测试通过”不等于 Task 2 审查通过。测试表面覆盖了七个名字，但其中若干断言没有真正锁定对应
合同。下一版应先强化 fixture，再修生产代码。

## 17. 独立审查的未解决问题

### Important 1：未执行 Region 仍获奖励

Region base 无条件加入评分。`k=0/6` 时零步角色仍能靠选择 Region 改变赢家，违反“非金币奖励必须
是状态增量”的设计原则。修复方向：只有执行前缀并产生到达或区域价值改善时才奖励。

### Important 2：循环 gate 是 plan-wide

一方拾币/探索会让另一方的 A-B-A 免罚。修复方向：对每个角色分别计算 pickup/view/progress gate，
共享金币只负责经济状态，不负责把两个角色的行为质量合并成一个布尔值。

### Important 3：行为测试合同不充分

见上一节。修复必须以能让旧行为失败的黑盒 fixture 开始，不能只提高断言数量。

### Important 4：最近敌人不参与金币竞速

Runtime 会记录最近敌人，但 fast 只阻挡本轮可见敌人格。设计要求最近敌人降低争抢收益。修复方向：
使用 1..2 轮年龄和距离构造有界 ETA 折扣，不能把未知敌人位置当硬阻挡。

### Important 5：缺少 Linux profile，性能远离目标

Windows P90 约 30us，而目标是服务器 `<1us`。已有结构计时但没有 GCC 14.3.1 Linux `perf`
证据。必须先确认热点排序，再做缓存、数据布局或 SIMD。

### Minor：兜底报告不准确

非法输入外层兜底是 `k=3/order=0`，正常 fast 内层兜底才是 `k=0/order=1`。

## 18. 已接受、已否决与尚未决定的方案

| 方案 | 状态 | 原因 |
|---|---|---|
| 固定 3+3 独立贪心 | 否决 | 无法把被困方步数让给高收益方，也无法正确联合占位 |
| 每目标一条确定 BFS 路线 | 当前采用 | 以有限质量换取常数规模和可解释性 |
| fast 使用 action-sequence beam | 否决/留给 balanced | 会显著扩大延迟和状态数量 |
| 选择后 collision repair | 明确否决 | 浪费步数并破坏后续动作语义 |
| 未知格套用模板墙 | 明确否决 | 违反迷雾可探索规则且对未知地图不安全 |
| 固定容量、无随机、无 I/O | 当前采用 | 低尾延迟、可重复、ABI 风险小 |
| fast 购买 VP | 暂不采用 | 没有净信息收益和终局费用的官方证据 |
| LTO/native flags | 暂不采用 | 当前实测没有改善 |
| AVX2/AVX-512/汇编 | 延后 | 只有 profile 证明独立热点后才值得承担平台风险 |
| balanced 宽度 24 联合 beam | 仅设计，未实现 | 质量优先的另一候选，不属于当前 fast 事实 |

## 19. 未来优化路线

### 阶段 0：先修正确性

1. 写真正能击穿旧行为的碰撞、bomb、NPC、共享 residual 和 official-simulator fuzz 测试。
2. 把 Region 奖励改为执行后的增量，并消除 `k=0/6` inactive target 的语义影响。
3. 把无收益 gate 改为 per-unit，补“一方收益、一方循环”回归。
4. 加入最近敌人 ETA/coin-race 折扣，但只作为收益折扣，不作为隐藏硬墙。
5. 统一非法输入和内部无计划兜底合同，并更新文档。

阶段 0 完成前，不应以“等价性能优化”名义改变 target tie、枚举顺序或评分尺度。

### 阶段 1：建立可信性能基线

在 Linux GCC 14.3.1 或实际提交工具链上：

- 固定物理核并记录 CPU、microcode、governor、turbo 和完整编译器版本。
- 每个 corpus 预热至少 10,000 次，再记录至少 100,000 次，重复至少 5 个进程。
- 同时报 median/P90/P99/max、cycles/call、target-count 分布和跨进程范围。
- corpus 至少覆盖 K7、K8 full-BFS、dense、已识别模板、顺序 500-round state、真实 map2/map3。
- 使用 `perf stat/record/annotate` 确认 enumeration 与 BFS 的热点排序。

批量平均只能称 throughput，不能冒充 per-call P90。200ns 级测量需要 invariant TSC 校准和空调用
底噪记录。

### 阶段 2：portable C++ 优化

按预计收益排序：

1. **DistanceField 去重和缓存**：key 为 `(target_cell, wall_generation)`；只有新确认墙、reset、
   rollback 或地图切换失效。识别地图后直接使用模板 target 距离，不再 BFS。
2. **BFS 数据化**：预计算 `neighbors[289][4]` 或使用 5 个 `uint64_t` 的 portable bitset
   wavefront；两个角色起点都 settle 后可提前停止。
3. **增量 unknown-view**：未知格首次变已知时更新最多 25 个 center，或使用 2D prefix sum；
   overlap 变为 O(1) 查询。
4. **RoutePrefixSummary 快路径**：预计算每个 `(unit,target,length)` 的精确摘要；两个前缀的
   gold/bomb masks 不相交且占位合法时 O(1) 合并，相交时回退当前精确六步慢路径。
5. **SoA 和安全剪枝**：压缩 Route/prefix，先做便宜合法性与严格 upper bound；相等分数不得剪枝，
   upper bound 必须包含 score、pickup 和 non-STAY tie-break。

工程估算是 portable 版首次 P90 3-8us、steady/recognized 1.2-4us，但这不是测量结果。每项必须
单独 A/B，未达到收益就撤回复杂度。

### 阶段 3：工具链和 SIMD

portable 版稳定后再比较 LTO、PGO、`-march=x86-64-v2/v3` 和 `-mtune`。PGO 训练集必须包含
动态 round、三图、不同出生边和真实 fast 回放，不能只训练固定 K7。

若 bitset BFS 经 `perf` 证明仍占总 cycles 至少 10%，可增加一个很小的 AVX2 内部接口，一次并行
扩展四个 289-bit frontier，并保留相同接口的 portable oracle。必须通过单 bit、边界、随机 mask、
完整 distance/route/GameOutput 差分。

### 阶段 4：汇编只做最后一公里

只有 intrinsics 仍留下独立且至少占 10% cycles 的五字 AND+popcount 热点时，才考虑极小 SysV
AVX-512 函数。必须有 CPUID/OSXSAVE dispatch 和 portable fallback。预估总收益只有约
0.05-0.2us；它不可能把当前 30us 直接变成 200ns。若编译器生成相同指令，不保留 `.S`。

### 阶段 5：行为层新方向

以下方向没有在当前分支完成，必须作为新设计而非 bugfix：

- 真正使用 `last_target` 做目标延续，但只奖励仍有边际价值的目标。
- 用每角色 ETA 和置信衰减评估最近金币、敌人竞速与 NPC 风险。
- 将 snapshot Region 从绝对 base 改为可解释的到达/价值增量。
- 引入残局领先保护：随剩余轮数和持币量提高风险厌恶，而不是全局固定权重。
- 在有官方证据时重新评估 VP，使信息增益与终局费用进入同一净收益模型。
- 用真实日志校准权重和场景分布，但不从历史对手动作反推不可观察的中间状态。

## 20. 性能优化必须保留的行为门禁

任何等价优化都必须保持：动态 `k=0..6`、canonical order、当前占位执行、vacated cell、共享递减
金币、有效 re-entry、炸弹 one-shot、3+ NPC、主动 STAY、无收益循环保护和零事后 collision repair。

重点风险与保护：

| 风险 | 必须的保护 |
|---|---|
| BFS cache 使用陈旧墙 | key 带 `wall_generation`，新墙/reset/rollback/地图切换失效 |
| unknown count 漂移 | 仅首次 observed 递减，覆盖 289 格累计识别和字节确定性 reset |
| prefix 快路径双算共享状态 | 只有 touched masks 严格不相交才 compose，否则 exact slow path |
| 压缩字段溢出 | score/carried/loss 保持 int32，窄字段先做范围证明 |
| dominance 改变 tie | upper bound 包含全部 tie 字段，相等时不剪枝 |
| SIMD 边界污染 | 清除 289 位以上高位和左右行边界，逐 distance field 差分 |
| CPU 非法指令 | 编译 guard、CPUID/OSXSAVE dispatch、强制 fallback 测试 |
| 代码尺寸反噬 I-cache | 每次记录 text、stack、cycles、branch/i-cache，不只看 wall time |

## 21. 原计划中尚未实现的相邻工作

### balanced v0.2

原设计是最多 12 个目标、4 个目标配对、宽度 24 的联合六层 beam，直接按官方执行次序扩展动作。
评分以 `100*(pickup-loss)` 为主，加入目标进展、最终未知视野并集、到达/区域增量、队友重叠、
敌人竞速和无收益循环。VP 只比较 0/1，预期只在明确正信息净收益时购买一次 7x7。

这个方案从未开始实现，不能把当前 balanced v0.1 当作该设计的半成品。若未来需要质量优先候选，
应重新评估 beam 宽度、接口复用和 P90 目标，不要直接恢复旧 Task 3。

### replay 质量门禁

原计划准备增加 testlog 内容分类和官方六步 own-unit 模拟，检查墙/队友拒绝、非零分配全 STAY、
循环与探索质量。该工作未完成。fast map 1 样本仍缺失，不能伪造补齐。

### Linux 与服务器验收

原计划包括 normal、ASan+UBSan、ELF/符号/依赖检查、100,000 调用分布和真实日志 replay。
当前 v0.2 只有本地构建与 Windows 行为/性能证据，没有竞赛服务器测试。后续若重启项目，服务器验证
必须由明确授权和用户当前规则决定，不能从历史计划自动恢复。

## 22. 发布与在线证据原则

- 历史版本目录只保留 `.so`，不保留 DLL、EXE、测试程序或源快照。
- `player.so` 仍是 v0.1 balanced，不应因本归档自动替换。
- 官方对局出现程序异常或非法输出时立即停止。
- 至少 10 场后胜率低于 40% 时停止该候选。
- 只有相对自有基线提高至少 5 个百分点且没有地图退化，才把结果当作发布依据。
- 样本不足统一写“未证实”，离线 replay 不得宣称胜率提升。

当前 v0.2 fast 没有官方比赛日志，所以它的行为质量和胜率结论均为未证实。

## 23. 给下一位开发者的接手建议

如果完全重开策略：保留“精确联合转移、动态 k/order、共享经济、未知墙安全、固定容量和黑盒行为门禁”
这些原则；目标池、路线宏、所有权重和防循环实现都可以重新设计。

如果只复用当前架构：先强化测试并解决 5 个 Important，不要先做 SIMD，也不要先调 `64/10/3`
等权重。正确性通过后，在 Linux 做 profile，再决定缓存、prefix summary 和数据布局。

如果只追求极低延迟：必须先明确允许牺牲哪些行为合同，并建立独立候选；不能悄悄削弱当前七项门禁
后仍称为等价 fast v0.2。

本归档最值得保留的核心不是某个分数，而是以下决策顺序：

```text
先保证官方语义合法
  -> 再精确计算共享净金币
  -> 再联合选择 k 和 order
  -> 再使用进展、探索和循环塑形
  -> 最后才根据 profile 优化数据流与指令
```

## 24. 原始资料索引

| 资料 | 用途 |
|---|---|
| `C++-rule/player.cpp` | 当前实现事实和全部权重 |
| `C++-rule/tests/test_player.cpp` | 当前行为 fixture 与官方 own-unit 模拟 |
| `docs/superpowers/specs/2026-08-13-goldrush-v0.2-strategy-design.md` | 原始设计意图 |
| `docs/superpowers/plans/2026-08-13-goldrush-v0.2-implementation.md` | 分任务实施与验收计划 |
| `.superpowers/sdd/goldrush-v0.2/task-2-report.md` | TDD RED/GREEN 和实现报告 |
| `.superpowers/sdd/goldrush-v0.2/task-2-review-report.md` | 独立审查与未解决问题 |
| `.superpowers/sdd/goldrush-v0.2/task-2-performance-report.md` | 分阶段性能调查与三层优化路线 |
| `.superpowers/sdd/goldrush-v0.2/progress.md` | 冻结状态和恢复点 |
| `aitreelog/v0/v0.1.md` | v0.1 数据、ABI、性能与线上历史 |
| `aitreelog/v0/v0.2.md` | v0.2 frozen candidate 摘要 |

