/* Glue TU for the upstream zstd fuzzer.c (single-shot / block-level API tests).
 * The upstream file is included verbatim with main() renamed; deterministic
 * entry points are exposed for the gtest wrappers. Upstream itself runs
 * basicUnitTests with constant seed 0 "for predictability".
 *
 * basicUnitTests() packs about 200 scenarios into one function and stops at
 * the first failed check. To report them individually (see
 * ../upstream_tests.cc) this TU intercepts the `test%3i : ...` banners
 * upstream already prints and records scenario boundaries; see
 * scenario_record.h. Interception works by defining `fprintf` as a macro
 * before including the upstream file: upstream's `#define DISPLAY(...)
 * fprintf(stderr, __VA_ARGS__)` is rescanned at each use site, so every
 * DISPLAY call routes through the hook.
 *
 * The included file is fuzzer_split.c, which tools/gen_split_sources.py
 * writes from the pristine upstream/fuzzer.c: the same file with a resume
 * point (sr_resume_point) in front of each scenario banner of basicUnitTests,
 * so that a failed scenario does not stop the scenarios after it. Every line
 * keeps its upstream line number.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenario_record.h"

/* Implemented in scenarios.cc. */
void harvest_fuzzer_on_banner(const char *text);
double harvest_fuzzer_scenario_limit(int id);

static int harvest_display_hook(FILE *stream, const char *fmt, ...);

/* Two scenarios of basicUnitTests call FSE_normalizeCount and
 * FSE_writeNCount. They are internal functions (lib/common/fse.h is not an
 * installed header), so a library with upstream's export control does not
 * export them. The suite does not report these two scenarios (see
 * scenario_list.h). basicUnitTests still runs through them, so their calls
 * go to the two functions below, which do nothing; the scenarios do not use
 * the return values. */
#define FSE_normalizeCount harvest_fuzzer_not_exported_normalizeCount
#define FSE_writeNCount    harvest_fuzzer_not_exported_writeNCount

#define fprintf harvest_display_hook
#define main    zstd_upstream_fuzzer_unused_main
#include "fuzzer_split.c"
#undef main
#undef fprintf
#undef FSE_normalizeCount
#undef FSE_writeNCount

size_t harvest_fuzzer_not_exported_normalizeCount(
    short *normalizedCounter, unsigned tableLog, const unsigned *count,
    size_t srcSize, unsigned maxSymbolValue, unsigned useLowProbCount)
{
    (void)normalizedCounter; (void)tableLog; (void)count; (void)srcSize;
    (void)maxSymbolValue; (void)useLowProbCount;
    return 0;
}

size_t harvest_fuzzer_not_exported_writeNCount(
    void *buffer, size_t bufferSize, const short *normalizedCounter,
    unsigned maxSymbolValue, unsigned tableLog)
{
    (void)buffer; (void)bufferSize; (void)normalizedCounter;
    (void)maxSymbolValue; (void)tableLog;
    return 0;
}

static int harvest_display_hook(FILE *stream, const char *fmt, ...)
{
    char buf[8192];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);

    harvest_fuzzer_on_banner(buf);

    fputs(buf, stream);
    return n;
}

static int run_basic(void)
{
    g_displayLevel = 3;   /* emit the banners the hook keys off */
    return basicUnitTests(0, 0.50);
}

/* Executes basicUnitTests once per library under test and records each
 * scenario; later calls reuse the record. */
int harvest_fuzzer_basic_recorded(void)
{
    return sr_run_once("fuzzer_basic", run_basic, harvest_fuzzer_scenario_limit);
}

int harvest_fuzzer_long(void)
{
    g_displayLevel = 3; /* show "test N :" banners so a failure pinpoints the sub-test */
    return longUnitTests(0, 0.50);
}

int harvest_fuzzer_fuzz(unsigned seed, unsigned nbTests, int bigTests)
{
    g_displayLevel = 3; /* show "test N :" banners so a failure pinpoints the sub-test */
    return fuzzerTests((U32)seed, nbTests, 0, 0 /* no wall-clock cutoff */,
                       0.50, bigTests);
}
