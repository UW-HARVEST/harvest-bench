/* Scenario-level results for the monolithic upstream unit-test functions.
 *
 * Upstream packs dozens of scenarios into one function that stops at the
 * first failed check, so one GoogleTest case for the whole function would
 * give one pass/fail bit for all of them, and one defect would hide every
 * scenario after it. This helper gives each scenario its own verdict while the
 * upstream function still runs only once per library under test.
 *
 * How it works:
 *   - The glue hooks the upstream progress printf and calls sr_scenario_start()
 *     when a scenario banner is printed (the banner parsing lives in
 *     scenarios.cc, next to the scenario tables).
 *   - sr_run_once() runs the upstream function in a forked child, which
 *     streams its progress to the parent through a pipe with unbuffered
 *     writes. The parent keeps the parsed record in process-local memory.
 *   - The upstream function is compiled from a generated copy
 *     (tools/gen_split_sources.py) with a call to sr_resume_point() in front of
 *     every scenario banner. At each resume point the process forks: the parent
 *     stays behind as a checkpoint of the state before the scenario, and the
 *     child runs on. When the child ends inside the scenario, for any reason
 *     (a failed check that calls exit(1), the function returning non-zero
 *     through `goto _output_error`, an assert, a crash, or the time limit), the
 *     checkpoint records that the scenario failed and continues after it. A
 *     failed check therefore leaves its scenario at once, as upstream does,
 *     and the scenarios after it still run. Nothing is replayed.
 *   - Each scenario has a time limit (scenario_limit, from the C reference
 *     timing). The parent stops a scenario that exceeds it; its checkpoint
 *     continues after it.
 *
 * Verdicts: a scenario passes when it started, ended at the next resume point
 * or at the normal end of the function, and the function returned 0 if it was
 * the last one. A scenario in which the run ended in any other way failed. A
 * scenario that never started (the harness deadline, or the run ended before
 * the first resume point) is NOT_REACHED. NOT_REACHED must be reported as a
 * test failure, not a skip: skipped tests leave the harness's denominator.
 *
 * Scenarios are not fully independent: a later scenario can read a buffer or
 * a context that a failed one did not produce. The checkpoint resumes with the
 * state from before the failed scenario, so such a dependent scenario fails as
 * well. That is a real dependency in the upstream test, not a cascade of this
 * helper.
 *
 * The implementation is C++ (scenario_record.cc) but the interface is plain C:
 * the translation units that include the upstream test sources must be C.
 * Nothing may throw across this boundary, so every entry point is noexcept.
 */
#ifndef HARVEST_SCENARIO_RECORD_H
#define HARVEST_SCENARIO_RECORD_H

#ifdef __cplusplus
#define SR_NOEXCEPT noexcept
extern "C" {
#else
#define SR_NOEXCEPT
#endif

#define SR_MAX_SCENARIOS 1024

typedef enum {
    SR_NOT_REACHED = 0,
    SR_PASSED = 1,
    SR_FAILED = 2
} sr_verdict_t;

/* Called from the suite's print hook when scenario `id` begins. No-op unless a
 * recording run is active. */
void sr_scenario_start(int id) SR_NOEXCEPT;

/* Called by the generated copy of the upstream function in front of the
 * banner of resume unit `unit`. Returns 0 to run the unit, or 1 when the run
 * ended inside the unit and this checkpoint continues after it. Returns 0 at
 * once outside a recording run. */
int sr_resume_point(int unit) SR_NOEXCEPT;

/* Ensures the record for `tag` exists: runs `body` in a forked child the first
 * time. `scenario_limit(id)` gives the time limit of scenario `id` in seconds;
 * id -1 is the set-up before the first scenario. Returns 0 on success. */
int sr_run_once(const char *tag, int (*body)(void),
                double (*scenario_limit)(int id)) SR_NOEXCEPT;

/* Verdict for scenario `id`, valid after sr_run_once(). */
sr_verdict_t sr_verdict(int id) SR_NOEXCEPT;

/* How scenario `id` failed, for the failure message ("" if it did not). */
const char *sr_failure(int id) SR_NOEXCEPT;

#ifdef __cplusplus
}
#endif
#endif /* HARVEST_SCENARIO_RECORD_H */
