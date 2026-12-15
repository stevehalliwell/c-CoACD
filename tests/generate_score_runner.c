#ifdef COACD_GENERATE_SCORE_BENCH
#define BENCH_GENERATOR
#include "bench.h"
BENCH_GENERATE_FILES("bench/score_bench.c")
#else
#define TEST_GENERATOR
#include "test.h"
TEST_GENERATE_FILES("tests/check_score_contract.c")
#endif
