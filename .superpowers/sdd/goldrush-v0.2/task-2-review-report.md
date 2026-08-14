# Task 2 Independent Review

Reviewed source identities:

- `C++-rule/player.cpp`: `75DB47A4B13781A1E77C76893C185B35BE0AE8FBAB5FDB66EE8C50C019F35327`
- `C++-rule/tests/test_player.cpp`: `841B752D1DB2B2B6F9706605B67D65146E8F85EF4CE7D40D3BDD954818B0C1A5`
- `C++-rule/Makefile`: `33CEBEAF2E3CD04D635662B75E8B9CA65DE21F6CE5812CF01DF74D1014EE597E`

## Findings

### Critical

None.

### Important

1. **An unexecuted region target contributes an absolute snapshot reward.**
   `C++-rule/player.cpp:1110` and `C++-rule/player.cpp:1111` add `Target::base`
   whenever either selected target is a region, regardless of that unit's allocated prefix,
   progress, or arrival. Because `C++-rule/player.cpp:1158` includes `k=0` and `k=6`, the
   zero-step unit can select a region and change the winning score without taking an action.
   This is neither a state delta nor a route-prefix result and directly violates the approved
   rule that non-gold rewards represent improvement, not absolute snapshot position/value.
   Gate region value on an executed prefix and score only arrival or region-value improvement.

2. **Cycle gating is plan-wide, so one productive unit disables protection for its no-gain
   peer.** `C++-rule/player.cpp:1115` applies reverse, recent-endpoint, and A-B-A penalties only
   if the *combined* plan has zero pickup, zero new view, and zero aggregate progress. A pickup
   or progress by unit 0 therefore exempts a no-gain A-B-A route by unit 1; the tie-break at
   `C++-rule/player.cpp:1132` then prefers more movement. The only cycle fixture contains no
   gold for either unit (`C++-rule/tests/test_player.cpp:180`), so it cannot expose this mixed
   useful/no-gain case. Compute the gain gate per unit (while retaining shared pickup state),
   then exempt only the unit whose repeated movement produced real pickup/view/progress.

3. **All seven black-box fixtures do not genuinely establish their named contracts.**
   The implementation report admits that the collision fixture passed v0.1
   (`.superpowers/sdd/goldrush-v0.2/task-2-report.md:41`), even though v0.1 called
   `legalizeJoint`; the assertions at `C++-rule/tests/test_player.cpp:174` and
   `C++-rule/tests/test_player.cpp:176` therefore do not detect the forbidden repair behavior.
   The dangerous-exit fixture puts a bomb and three NPCs on the same cell
   (`C++-rule/tests/test_player.cpp:215` and `C++-rule/tests/test_player.cpp:219`), an
   impossible official state, and cannot independently catch omission of either risk model.
   The split-gold fixture uses two distinct coin cells (`C++-rule/tests/test_player.cpp:240`
   and `C++-rule/tests/test_player.cpp:241`), so its total at
   `C++-rule/tests/test_player.cpp:250` cannot catch per-unit double counting of one shared
   residual. Finally, the 500-round fuzz loop only calls `checkOutput`
   (`C++-rule/tests/test_player.cpp:493` and `C++-rule/tests/test_player.cpp:523`); it does not
   run the official own-unit simulator or check wall, teammate, or visible-enemy rejection.
   Replace these with fixtures that fail the old behavior and isolate each official rule.

4. **Recent visible enemies never reduce fast's coin-race value.** Runtime observation records
   `last_enemy`/`enemy_seen` at `C++-rule/player.cpp:207`, but the fast target and joint scoring
   path uses only current-cell `enemyAt` rejection (`C++-rule/player.cpp:950` and
   `C++-rule/player.cpp:1061`). The approved design requires visible enemies to be blocked and
   recent enemies to reduce contested pickup value. As written, a one- or two-round-old enemy
   adjacent to remembered gold has no effect on predicted pickup or target ranking. Add the
   bounded recent-enemy ETA/race discount without turning unknown occupancy into an illegal
   move.

5. **The required performance profiling has not been done, while measured latency remains far
   outside the target.** The report describes only structural profiling
   (`.superpowers/sdd/goldrush-v0.2/task-2-report.md:102`) and supplies no function timings,
   sampled profile, operation counts, or representative-input breakdown. The controller P90 is
   30 us versus the approved server target below 1 us. Source inspection shows avoidable work:
   repeated 25-cell `unknownView` scans inside full-grid target scans
   (`C++-rule/player.cpp:818`), a BFS for every non-HOLD target
   (`C++-rule/player.cpp:1148`), a `viewOverlap` scan for every candidate
   (`C++-rule/player.cpp:1103`), and duplicate zero-step target choices because both target loops
   remain active for `k=0/6` (`C++-rule/player.cpp:1156`). Obtain actual GCC 14.3.1 Linux profile
   evidence first, then prioritize cached/bitset views, recognized-map distances, prefix
   summaries, and canonicalizing the inactive unit's target. This can be done without weakening
   the seven behavioral gates.

### Minor

1. **The report overstates the fast fallback contract.** It says fast always falls back to
   `k=0`, `order=1` (`.superpowers/sdd/goldrush-v0.2/task-2-report.md:61`), but null or
   negative-round input returns the outer fallback `k=3`, `order=0` at
   `C++-rule/player.cpp:1207` through `C++-rule/player.cpp:1212`. Official calls should be valid,
   so this is not a gameplay blocker, but either make the exported fallback strategy-specific
   or narrow the report claim.

## Spec Compliance

1. **Seven fixtures: Fail.** The trapped allocation, empty-map cycle, vacated-cell order, and
   profitable re-entry assertions exercise useful observable behavior. The collision fixture
   did not detect v0.1 repair, the risk state is impossible and conflated, and split gold does
   not test one shared cell. The simulator implements own-unit order, wall/teammate rejection,
   and residual pickup, but not visible-enemy rejection or loss accounting.

2. **Target pool/BFS/enumeration: Pass with performance qualification.** The pool is capped at
   four gold, up to two separated frontier entries, one region, and HOLD. BFS is fixed-array,
   blocks cumulative known walls, allows unknown cells, and produces one deterministic route per
   unit-target. Canonical order handling yields at most `8*8*12 = 768` evaluations, below 896,
   but inactive-unit target identities are still redundantly enumerated for `k=0/6`.

3. **Route-prefix indexing: Pass.** Unit 0 consistently uses prefix `k`; unit 1 uses prefix
   `6-k`, independent of execution order. A second-executing unit starts from its own initial
   position while teammate occupancy reflects the first unit's final position. The separate
   absolute region reward in Important finding 1 is not a prefix-indexing error, but it can
   override correct prefix scores.

4. **Shared transition semantics: Partial.** Per-cell residual gold and repeated ceiling-65%
   pickup are shared across both units; carried gold is updated before bomb/NPC percentage loss;
   bombs are consumed once; 3+ visible NPC loss is applied on entry; current visible enemies,
   walls, and teammate occupancy invalidate a plan; and vacated cells work according to order.
   Recent-enemy race risk is missing, and the tests do not independently prove bomb, NPC, enemy,
   or same-cell cross-unit residual behavior.

5. **No repair/legalize: Pass.** Fast rejects an invalid candidate at
   `C++-rule/player.cpp:1061` and writes the selected route directly. `legalizeJoint` and its only
   call are inside the balanced conditional (`C++-rule/player.cpp:277` and
   `C++-rule/player.cpp:683`).

6. **Cycle behavior: Fail.** Profitable re-entry is preserved by the pickup gate, but the global
   gate does not prevent an unproductive peer from cycling alongside a productive unit.

7. **Unknown map and runtime constraints: Pass with a test gap.** Only observed walls block;
   unknown cells are traversable by BFS. The fast decision path uses fixed-capacity arrays and
   has no heap allocation, exceptions, randomness, threads, logging, or I/O. The 500-round fuzz
   test validates ABI ranges only, not generated-plan legality.

8. **Balanced isolation: Pass.** Task 2 logic is inside `STRATEGY_FAST`; the conditional moves
   around existing helpers do not alter balanced behavior. The supplied balanced suite and the
   independently rerun existing controller binary both pass. Task 1 shared runtime remains
   present.

9. **Performance evidence: Fail.** Windows distribution measurements exist and are reported
   honestly, but the required profiling after missing the target is absent. Linux GCC 14.3.1,
   sanitizers, and server measurements remain explicitly outstanding.

10. **Report/ABI/artifacts: Pass with one minor correction.** All three reviewed source hashes
    match the review package. The existing production DLL exports only `moveDecision`.
    `C++-rule/player-balanced.so`, `C++-rule/player-fast.so`, `C++-rule/player.so`, and both
    `C++-rule/releases/v0.1/` files match the approved v0.1 hashes. `GameInput`/`GameOutput` ABI
    assertions remain 1444/36. Platform limitations and the unmet performance gate are reported
    accurately; only the malformed-input fallback claim is too broad.

## Code Quality Verdict

**Changes requested.** The implementation is bounded, deterministic, legible, and substantially
closer to the approved joint planner than v0.1. Exact own-unit collision, shared residual gold,
bomb/NPC arithmetic, and vacated-cell order are implemented coherently. Approval is blocked by
the free region reward, plan-wide cycle exemption, missing recent-enemy race handling, inadequate
behavioral fixtures, and lack of required profiling.

## Spec Compliance Verdict

**Not approved for Task 2 completion.** Items 2, 3, 5, 7, 8, and most of 10 comply; items 1, 6,
and 9 fail, while item 4 is incomplete. No Critical finding was identified, but the five
Important findings require correction or explicit design/controller disposition before the
ledger advances to Task 3.
