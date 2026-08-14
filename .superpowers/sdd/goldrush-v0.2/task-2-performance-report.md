# GoldRush v0.2 fast 性能调查报告

## 结论摘要

- 当前 MinGW x86-64 的官方固定夹具实际产生 `K=7` 个目标、`588` 个 canonical
  联合计划。100,000 次预热调用的近期重复结果为 median `28-29us`、P90
  `28-30us`；本次批量摊销测得 median `28.63us`、P90 `28.96us`。
- 隔离阶段的 median 总和与端到端吻合：联合枚举约 `16.0us`（约 56%）、BFS
  `7.81us`（约 27%）、route 构造 `2.69us`（约 9%）、目标池 `1.88us`
  （约 7%）、observe `0.19us`（不足 1%）。优化应先改算法与布局，不应先写汇编。
- `K=8` 场景有 `768` 个 canonical 计划，不是 896 个。`896=8*8*7*2` 是未把
  `k=0/6` 的重复 order canonicalize 前的设计上界；当前源码每个目标对只评估 12
  个 schedule。
- 用户给出的约 `200ns P90` 无法由当前 Windows 单次计时验证：MinGW
  `steady_clock` 的实测粒度约 `1us`。批量测量中，仅 `observe` 已需 sparse
  `0.14-0.20us`、dense `0.36us`，尚未构建目标、寻路或评估计划。因此在 289 格
  observation 和当前七项行为门禁下，代表性动态输入的 200ns P90 不可信；它更可能
  来自空 ABI、固定输入缓存、不同计时边界或更弱的行为合同。
- 建议先用 portable C++ 完成三件事：精确 route-prefix 摘要及“不相交快路径”、
  按墙版本缓存/去重 BFS 并在地图识别后直接读模板距离、增量未知视野计数和 O(1)
  视野并集。之后才用 Linux `perf` 决定是否值得使用 AVX2/POPCNT；当前没有支持
  手写汇编进入生产代码的证据。

## 调查边界与环境

本调查只读分析了：

- `C++-rule/player.cpp`
- `C++-rule/tests/test_player.cpp`
- `.superpowers/sdd/goldrush-v0.2/task-2-brief.md`
- `docs/superpowers/specs/2026-08-13-goldrush-v0.2-strategy-design.md`
- Task 2 实施计划、进度 ledger 和 Task 2 报告

没有修改策略、测试、Makefile、`.so` 或发布目录。调查结束时三个受保护文件的
SHA-256 仍为：

| 文件 | SHA-256 |
|---|---|
| `player.cpp` | `75DB47A4B13781A1E77C76893C185B35BE0AE8FBAB5FDB66EE8C50C019F35327` |
| `tests/test_player.cpp` | `841B752D1DB2B2B6F9706605B67D65146E8F85EF4CE7D40D3BDD954818B0C1A5` |
| `Makefile` | `33CEBEAF2E3CD04D635662B75E8B9CA65DE21F6CE5812CF01DF74D1014EE597E` |

测量主机是 AMD Ryzen 9 8940HX（16C/32T，系统报告 nominal 2395 MHz），编译器是
MinGW GCC 16.1.0、Binutils 2.46。缓存 Docker Linux 镜像没有 C/C++ 编译器，WSL
发行版枚举被环境拒绝，因此本报告不是 GCC 14.3.1 Linux 或比赛服务器的最终证据。
临时夹具将当前源码包含到同一翻译单元，直接计时匿名命名空间内的阶段；所有临时
源码、PE、对象和 profile 文件均已清除。

## 调用图和操作成本

```text
moveDecision
  -> Runtime::observe
  -> fastDecision
       -> buildTargets
            -> visibleGoldValue / unknownView / runtime.distance
       -> K * buildDistanceField
       -> 2K * buildRoute
            -> safeContinuation / unknownView / recentEndpointPenalty
       -> K^2 * 12 * evaluateFastPlan
            -> official-order legality/shared-gold/bomb/NPC simulation
            -> viewOverlap / cycle and endpoint score
       -> write GameOutput and last_target
```

下表中“上界/计数”来自源码；时间是本机实测。`K<=8`，`H` 是非 HOLD 目标数，
通常 `H=K-1`。

| 阶段 | 当前工作量 | 关键成本 |
|---|---|---|
| `observe` | 固定读 289 个 `int`；对 V 个非 UNKNOWN 格写 terrain/content/last_seen，并做 1-3 个仍存活模板比较；另有 2 个单位、2 个敌人和最多 7 NPC | round 0/rollback 额外重置约 2 KiB 可变状态；不重建 250 KiB 模板距离 |
| `buildTargets` | 1 次 289 格金币扫描、最多 2 次 289 格 frontier 扫描、1 次 289 格 region 扫描 | 最坏约 1156 个主循环；每个 frontier 候选又做 25 格 `unknownView`，即最多约 `2*289*25=14,450` 个 terrain 探测，尚未计金币/region view |
| `buildDistanceField` | K 次 289-byte memset；每个非 HOLD BFS 最多出队 289 格、检查 1156 条方向边 | K7 无墙上界约 1,734 次出队和 6,936 次邻边检查；K8 为 2,023 和 8,092 |
| `buildRoute` | `2*K*6` 个 route depth，即 K7 为 84、K8 为 96 | 每 depth 固定计算 final unknown/recent/NPC/progress；寻路或 continuation 最多再检查 4 个邻居，每个 continuation 邻居可做 25 格 view 和最多 8 个近期端点比较 |
| target/k/order | 每目标对 12 个 canonical schedule | `k=0` 仅 order 1，`k=6` 仅 order 0，`k=1..5` 各 2 个 order；K7=588，K8=768 |
| `evaluateFastPlan` | 每计划最多 6 个 action slot | 每个非 STAY 动作检查墙、2 个敌人和队友；touched gold 与 bomb 都在线性 0..6 小数组中查找；每计划另做 0..25 格 view overlap |

更具体的组合上界：

- K7：588 个计划，最多 3,528 个 action slot，最多 14,700 个 overlap terrain probe。
- K8：768 个计划，最多 4,608 个 action slot，最多 19,200 个 overlap terrain probe。
- 六个不同 touched cell 的线性查找最多比较 `0+1+...+5=15` 次；bomb 列表另有相同
  形状。单次很小，但会被 588/768 倍放大。

布局证据：

- `sizeof(Runtime)=252,292`，其中三张 `289*289` uint8 距离表约 250 KiB。
- `sizeof(Route)=244`；`Route routes[2][8]` 占 3,904 bytes，8 个 field 另占 2,312
  bytes。
- MinGW 反汇编显示 `fastDecision` 栈帧为 `0x1f38=7,992` bytes，函数机器码约
  25,264 bytes，静态反汇编中有约 887 条条件/无条件跳转指令。大部分 helper 已被
  内联进这一大函数，存在分支和 I-cache 压力。
- GCC vectorization report 只自动向量化了 `recentEndpointPenalty` 等少量直线循环；
  BFS、target、route、view overlap 和联合枚举均因控制流或嵌套循环未向量化。

## 实测证据

### 计时器与 ABI 底噪

100,000 次相邻 `steady_clock::now()`：median `0ns`、P90 `0ns`、P99 `1000ns`、
max `3000ns`。这表明 Windows/MinGW 单次样本只能可靠区分微秒级延迟，不能证实或
否定 200ns P90。

批量摊销 1,000 次后：

| 路径 | median | P90 | 解释 |
|---|---:|---:|---|
| noinline 空 wrapper | 1ns | 2ns | 调用和 volatile checksum 底噪 |
| `moveDecision(nullptr)` | 0ns | 1ns | 仅构造 fallback，编译器高度优化；不是有效游戏调用 |

这些数字只说明 ABI/夹具下界，不能外推到读取 `GameInput` 的合法决策。

### 官方固定热夹具：K7 / 588 计划

每个阶段独立重复，短阶段使用批量摊销：

| 阶段 | median | P90 | P99 | 约占阶段 median 总和 |
|---|---:|---:|---:|---:|
| observe | 0.187us | 0.203us | 0.281us | 0.7% |
| buildTargets | 1.875us | 1.875us | 2.125us | 6.6% |
| 全部 BFS | 7.812us | 8.000us | 11.625us | 27.4% |
| 14 条 route | 2.687us | 2.687us | 3.000us | 9.4% |
| 588 计划枚举 | 16.000us | 17.000us | 19.000us | 56.0% |
| fastDecision，不含 observe | 29.000us | 29.000us | 33.000us | - |
| moveDecision，100-call batch | 28.630us | 28.960us | 30.080us | - |

阶段 median 总和为 28.561us，与端到端 28.630us 对齐。昨日 controller 构建的同一
源码测试程序在本次调查中连续三次运行得到：

```text
median 29us / P90 30us / max 161us
median 28us / P90 29us / max 253us
median 28us / P90 28us / max 174us
```

这也与 Task 2 报告的 fresh MinGW `27us/28us` 和 controller 的 `29us/30us`
一致。单次 max 易受 Windows 调度影响，不能作为服务器尾延迟结论。

### K8 和动态输入

K8 fixture 保持四个 gold、两个分离 frontier、一个 region 和 HOLD，未知格可走，
所以七个非 HOLD BFS 都遍历近完整地图：

| 阶段 | median | P90 |
|---|---:|---:|
| sparse observe | 0.140us | 0.140us |
| dense 289-cell observe | 0.359us | 0.359us |
| buildTargets | 1.000us | 1.062us |
| 全部 BFS | 9.000us | 9.062us |
| 16 条 route | 3.125us | 3.125us |
| 768 计划枚举 | 22.000us | 22.000us |
| fastDecision，不含 observe | 35.000us | 35.000us |

K8 固定热输入的 batch P90 在两次运行中为 `36.4-37.33us`。500-round 动态序列
预先构造输入，顺序更新 persistent state，改变单位行、四处金币、bomb、0..7 NPC、
enemy 和 snapshot；100,000 个单次样本为 median `44us`、P90 `46-47us`、P99
`50-51us`、max `154-188us`。它是压力型合成序列，不是胜率或真实回放证据，但比
固定网格只改变 round 更能暴露分支和状态成本。

### 工具链实验

- `-O3 -march=native -flto` 在当前 AMD 主机没有收益：K8 fixed batch P90
  `37.87us`，dynamic P90 `47us`；普通 `-O3` 分别为 `36.4-37.33us` 和
  `46-47us`。编译开关不能替代算法优化。
- MinGW `gprof` 生成了报告但没有有效 sample/call 数据，不能作为热点证据。
- PGO 生成阶段因 MinGW 在含中文工作路径中的 `.gcda` 路径编码失败，USE 编译明确
  报告 missing-profile；因此没有把所谓 PGO 结果计入证据。应在 ASCII 路径的 Linux
  GCC 14.3.1 环境重做。
- 上面的阶段计时、反汇编、代码尺寸和 vectorization report 是实测；下面的收益区间
  是工程估算，必须由下一轮 A/B 测量确认。

## 200ns 可行性判断

200ns 在 2.4 GHz 约为 480 cycles，在 5 GHz 也只有 1,000 cycles。当前合同每次至少
接收一份 1,444-byte `GameInput`，语义上检查 289 个 grid cell，并维护累计 terrain、
last_seen、敌人/NPC 和 endpoint 状态。随后还必须生成动态 k/order 且保持 shared gold、
占位顺序、bomb、NPC、循环和 re-entry 的精确结果。

当前可直接测得的下界是：

- sparse observe P90 `0.14-0.20us`；
- 289 格全观察 P90 约 `0.36us`；
- 官方合法固定输入完整调用 P90 约 `29us`；
- K8 动态压力输入 P90 `47us`。

即使把全部 BFS、route 和联合模拟假设为零成本，dense observe 也已超过 200ns。对
代表性输入，200ns P90 与当前合同不相容。若 leaderboard 数字真实，必须先澄清：

1. 是否只计 ABI 空调用或排除了 observe/目标构建；
2. 是否在一个完全相同的热输入上批量计平均数而称为 P90；
3. 是否缓存了整个输入到输出且没有跨 round persistent-state 语义；
4. 是否目标数、k/order、shared residual 或行为门禁比本项目少；
5. 是否计时器分辨率低于被测值而把 0/1 tick 误换算。

在不改变行为的前提下，portable 重构把稳定 P90 推到低个位微秒是合理目标；`<1us`
需要高度压缩的数据流、极高缓存命中和服务器实测支持。`200ns` 不应作为当前实现的
验收门槛。

## 三层优化路线

### 第一层：portable C++，权威实现

1. **按 target cell 去重并缓存 DistanceField。**
   - 同一轮不同类型但同 cell 共用一个 field；HOLD 不建 field。
   - persistent cache key 为 `(target_cell, wall_generation)`。未知格本来就按可走处理，
     新观察到 passable 不必失效；只有首次确认 wall、reset/rollback 或地图模型切换才
     增加 generation。
   - `map_id!=0` 时，地图无向，直接引用或复制 `runtime.distances[map][target]`，不跑 BFS。
   - 复杂度：中；风险：中（失效条件必须完整）；估算节省：steady/recognized 6-9us，
     首次未识别轮较少。

2. **把 BFS 改为 cell-id 邻接表或 portable bitset wavefront。**
   - 预计算 `neighbors[289][4]`，用 sentinel 表示边界；known-wall bitset 单独过滤，消除
     热循环中的 `/17`、`%17` 和重复 `inside/wallAt`。
   - 另一方案以 5 个 `uint64_t` 表示 289 格，逐层扩展 frontier；仍写出精确 uint8
     distance，绝不近似路径。
   - reverse BFS 只需持续到两个单位起点均 settle；目标较近时可提前停止。
   - 复杂度：中；风险：中；估算把首次 K8 BFS 从约 9us 降至 2-5us。

3. **增量维护 5x5 unknown count，并以二维前缀和做 view overlap。**
   - 一个格首次从 unknown 变为 observed 时，只对覆盖它的最多 25 个 center 递减
     `unknown_view[cell]`；reset 恢复。
   - 每轮也可从 unknown bitset 构造 18x18 prefix sum。重叠矩形变成 4 次表读，而不是
     每个计划 0..25 次 terrain probe。
   - 复杂度：低到中；风险：低到中；估算节省 target/route/enumeration 合计 1-4us，
     dense frontier 扫描受益最大。

4. **建立 exact RoutePrefixSummary 和不相交快路径。**
   - 对每个 `(unit,target,length=0..6)` 预计算 endpoint、cell/action 序列、non-STAY、
     progress、unknown、reverse/stay/recent，以及按本单位初始 carried gold 精确执行后的
     pickup/loss。
   - 若两个 prefix 的 gold-cell mask 和 one-shot bomb mask 不相交，且 occupancy/order
     检查通过，可 O(1) 合并两个已精确计算的摘要；若相交，回退当前六步 shared
     residual 模拟。单 route 内 re-entry 仍在摘要中逐步计算。
   - 这不是近似。fast path 条件本身证明两个单位的共享经济状态独立；任何相交都进入
     慢路径。
   - 复杂度：中到高；风险：高（gold re-entry、bomb one-shot、NPC 和 order）；估算把
     枚举从 16-22us 降至 2-7us，取决于真实相交率。

5. **压缩 Route 为 SoA/prefix 表。**
   - cell 用 `uint16_t`，action/flags/count 用 `uint8_t`，短 progress/penalty 经范围证明后
     用 `int16_t`；避免 244-byte AoS route 和约 8 KiB fast stack frame。
   - target pair/schedule 循环按连续数组读，先算便宜的 legality/upper bound，再访问
     gold/hazard 慢路径。
   - 复杂度：中；风险：中（溢出和 tie-break）；估算额外 10-25%，并减少 I-cache/stack
     压力。

6. **只做可证明的 dominance/branch-and-bound。**
   - upper bound 必须覆盖 net gold、progress、view、region bonus 和 tie-break 的 pickup/
     non-STAY；只在严格不可能优于 best 时剪枝，分数相等不得误剪。
   - `k=0/6` 的未执行 target 当前仍会影响 region bonus 和 same-target penalty，不能简单
     删除；应先把这部分元数据折叠成等价类。
   - 复杂度：高；风险：高；收益高度依赖场景，必须记录 evaluated/pruned/slow-path
     counters 后决定保留。

第一层完整实施后的工程估算：首次无缓存 P90 `3-8us`，steady cached/recognized
`1.2-4us`。这不是测量结果；每一步都应独立 A/B，未达到预期就撤回该复杂度。

### 第二层：GCC/Clang x86-64 扩展和 intrinsics

先在 Linux 做 PGO/LTO/目标架构矩阵。当前 MinGW 的 native+LTO 无收益，说明只换 flags
不足。PGO 必须用动态 round、三图/不同出生边和真实 fast map2/map3 replay 训练；不能只
训练固定 K7 fixture。服务器 CPUID 确认后再比较 `-march=x86-64-v2/v3`、`-mtune`、LTO
和 PGO。

可测试的精确 AVX2 小接口是 bitset BFS 的“一层四目标扩展”：

```cpp
void expandBfs4Avx2(const uint64_t frontier[4][5],
                    const uint64_t passable[5],
                    const uint64_t seen[4][5],
                    uint64_t next[4][5]) noexcept;
```

- 语义：对四个 target 的 289-bit frontier 各做上下左右一步扩展，清除边界高位、wall
  和 seen；只负责一层，距离写回仍由 portable caller 完成。
- CPU：AVX2；建议同时确认 BMI1/POPCNT，但接口本身不依赖它们。
- 编译保护：`#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))`，函数
  使用 `__attribute__((target("avx2")))`；进程初始化后用
  `__builtin_cpu_supports("avx2")` 选择函数指针。
- fallback：相同接口的 `expandBfs4Portable`，只用 `uint64_t` shift/and/or。
- 差分：对三张模板、空图、边界单 bit、所有单墙位置和至少 100,000 个随机
  passable/frontier/seen mask 比较 5 words；再比较完整 289-byte distance fields、routes
  和最终 `GameOutput`。

在第一层 SoA 完成后，也可让编译器按 8 个 disjoint summaries 批量计算无分支基础分；
shared gold、collision 或 hazard 相交仍走 scalar exact path。预期第二层相对优化后的
portable 版再降 10-35%，可能达到 steady `0.9-3us`、首次 `2.5-6us`。必须保留 portable
结果作为权威 oracle。

### 第三层：极小手写汇编，仅在 perf 证明后

当前没有足够证据写汇编：最大的 measured block 是 16-22us 的分支型联合状态机，不能
用一个安全的小汇编函数替代；手写整段会把七项行为门禁、SysV ABI 和维护风险绑在一起。

若完成 bitset 布局后 `perf annotate` 证明五字 AND+popcount 占总 cycles 至少 10%，唯一
合理的候选接口是：

```cpp
extern "C" uint32_t goldrushPopcountAnd5(const uint64_t a[5],
                                         const uint64_t b[5]) noexcept;
```

- 语义严格为 `sum(popcount(a[i] & b[i]))`，`i=0..4`；调用方负责清除第 289 位以上高位。
- 汇编版 CPU：AVX-512F + AVX-512VL + AVX-512VPOPCNTDQ；SysV x86-64 ABI，`a` 在 RDI、
  `b` 在 RSI、结果 EAX，无栈、无调用、无全局状态。
- 运行保护：仅 ELF x86-64 构建 `.S`；`__builtin_cpu_supports("avx512vpopcntdq")`
  为真且 OS XSAVE 支持 ZMM 后才安装函数指针。否则调用五次 `__builtin_popcountll` 的
  portable C++ fallback。Windows 和未知服务器默认永不进入汇编。
- 差分：全零、全一、每个单 bit、边界 bit 288/289、交错 mask 和至少 1,000,000 个随机
  pair；强制 dispatch on/off 后逐输出比较全部七个 fast behavior gates、500-round fuzz、
  reset determinism 和所有可用 replay。

即使该 kernel 有收益，预计总延迟收益也只有约 0.05-0.2us 或低个位百分比；它不可能把
30us 变成 200ns。若编译器 intrinsics 生成同样指令，就不应保留 `.S`。

## 正确性风险和门禁

任何性能分支都必须继续满足：动态 `k=0..6`、canonical order、按当前占位执行、vacated
cell、shared decreasing gold、profitable re-entry、bomb one-shot、3+ NPC、active STAY、
no-gain cycle 和零事后 collision repair。重点风险如下：

| 风险 | 必须的保护 |
|---|---|
| BFS cache 使用陈旧墙 | key 包含 wall_generation；首次发现 wall、reset、rollback、地图切换失效 |
| unknown count 漂移 | 仅首次 observed 时递减；289-cell 累计识别和 byte-deterministic reset 测试 |
| prefix 快路径双算共享金币/bomb | 仅跨单位 touched masks 严格不相交时 compose；否则 exact slow path |
| 压缩字段溢出 | 对 score/carried/loss 保持 int32；每个窄字段加 compile-time/runtime 范围测试 |
| dominance 改变 tie | upper bound 包含 score/pickup/non-STAY；相等时不剪枝，保持原枚举顺序 |
| SIMD 边界污染 | 每层 mask 掉 289 位之外和左右行边界；逐 distance-field 差分 |
| CPU 非法指令 | compile guard、CPUID+OSXSAVE runtime dispatch、强制 fallback CI |
| 代码尺寸反噬 I-cache | 每次提交记录 text size、cycles、i-cache/branch counters，不只看 wall time |

逐输出差分应比较完整 36-byte `GameOutput`，而不只比较 score 或合法性。性能重构若有意
改变 target tie-breaking，应先提出独立 A/B 设计和新测试，不能混在“等价优化”中。

## GCC 14.3.1 Linux 测量计划

1. **构建两个 binary。** release binary 使用提交 flags；profile binary 另加 `-g` 和
   `-fno-omit-frame-pointer`。静态构造的模板 all-pairs distance 是进程启动成本，默认不
   计入 warmed call，另报一次 cold-start。
2. **固定环境并记录。** 输出 `lscpu`、microcode、kernel、governor、turbo 状态和编译器
   完整版本；用 `taskset` 固定一个物理核，避免同核 SMT 干扰。不要静默修改服务器系统
   设置。
3. **校准计时。** 同时测空 wrapper、`moveDecision(nullptr)` 和合法最小输入。对 200ns
   级候选使用 invariant TSC（LFENCE/RDTSC、RDTSCP/LFENCE）并报告未扣底噪 raw cycles；
   用 `CLOCK_MONOTONIC_RAW` 校准频率。批量平均只能叫 throughput，不能冒充 per-call P90。
4. **每个 corpus 先预热至少 10,000 次，再记录至少 100,000 次。** 报 median/P90/P99/max、
   cycles/call 和 target-count 分布；至少重复 5 个进程，报告跨进程范围。
5. **输入集合。**
   - 当前官方固定 K7 fixture；
   - 本报告的 K8 fog/full-BFS 压力形状；
   - full-visible dense 和三张累计识别后的 template；
   - 顺序 500-round dynamic state，不在每次调用前 reset；
   - 可用真实 fast map2/map3 replay；明确标记 fast map1 缺失。
6. **硬件 counters。** `perf stat -r 10` 至少记录 cycles、instructions、branches、
   branch-misses、L1-dcache-loads/misses、LLC-loads/misses；`perf record -e cycles:u -g`
   后 `perf report/annotate` 定位 `fastDecision` 内部热点。阶段 timer 只放 benchmark build，
   不进入提交 `.so`。
7. **flags 矩阵。** baseline O3、LTO、PGO、服务器支持的 x86-64 level/`-mtune` 分开比较；
   PGO 训练 corpus 与验证 corpus 分离。只有至少 5 次进程重复都改善 P90/P99 才采用。
8. **正确性和 ABI。** 每个候选先跑 fast+balanced tests、七项 gate、500-round fuzz、
   ASan+UBSan 和逐输出 differential；再用 `file/readelf/nm -D/ldd -r` 验证 ELF64
   x86-64、`GameInput=1444`、`GameOutput=36`、小于 16 MB 且仅导出 `moveDecision`。

## 按收益排序的下一组实验

1. 在 GCC 14.3.1 Linux profile build 重做本报告的五阶段计时和 `perf stat/record`；先确认
   MinGW 的 56% enumeration、27% BFS 排名是否在服务器成立。
2. 实现模板距离直取、同 cell 去重和 `(target_cell,wall_generation)` field cache；加
   hit/miss benchmark counter，目标是 steady BFS P90 从 8-9us 降到 1us 以下。
3. 实现 unknown-view 增量表和 overlap prefix query；逐 cell 与现有 25 格循环差分，目标
   是 target+view 总成本下降至少 2 倍。
4. 实现 RoutePrefixSummary 的 disjoint exact fast path，同时记录 fast/slow hit rate；强制
   所有相交 fixture 走 slow path，目标是 enumeration P90 从 16-22us 降到 5us 以下。
5. 压缩 Route/Prefix 为 SoA，加入精确 occupancy precheck 和不改变 tie 的 upper bound；
   同时检查 text size、stack frame、branch misses 和 i-cache。
6. 对优化后的 portable 版运行 PGO/LTO/架构 flags 矩阵。当前 native+LTO 已证明不是现状
   的快速解法。
7. 只有 bitset BFS 或 popcount 在 `perf` 中单独占总 cycles 至少 10% 时，才实现 AVX2
   kernel；只有 intrinsics 仍留下明确热点时，才比较五字 AVX-512 汇编接口。

建议把 `<10us` 作为第一阶段 portable 门槛，随后争取服务器 `<1us` steady P90；任何
速度结果都必须附 target-count/corpus。200ns 仅保留为待澄清的外部参考，不应驱动削弱
七项行为门禁。
