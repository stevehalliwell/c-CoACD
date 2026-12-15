/* MIT License. See LICENSE. Copyright (c) 2026 Steve Halliwell. */
#ifndef BENCH_H
#define BENCH_H
/*
Tiny benchmark helper plus optional benchmark-runner generator.
Quick map:
- macros: benchmark declaration
- runtime: minimal timed batch runner
- generator: discover benchmarks, write runner source, print results
*/
#include "base.h"
#include <float.h>
#if defined(__GNUC__) || defined(__clang__)
#define BENCH_RUNTIME_UNUSED __attribute__((unused))
#define BENCH_UNUSED __attribute__((unused))
#else
#define BENCH_RUNTIME_UNUSED
#define BENCH_UNUSED
#endif
enum { BENCH_MAX_BATCHES = 4096 };

typedef struct bench_result {
    const char *name; /* NULL on a refused workload or failed clock read. */
    uint64_t warm_count;
    uint64_t iterations_per_batch;
    uint64_t batch_count;
    uint64_t kept_count;
    uint64_t total_counted_us;
    uint64_t mean_ps_per_op;
    uint64_t mode_ps_per_op;
    uint64_t stddev_ps_per_op;
    uint64_t cv_ppm;
    int reliable;
} bench_result;
typedef struct bench_runtime_config {
    double outlier_sigma;
    uint64_t warm_scale;
    uint64_t iter_scale;
    uint64_t batch_scale;
} bench_runtime_config;
static BENCH_RUNTIME_UNUSED bench_runtime_config bench_config = {
    .outlier_sigma = 2.5,
    .warm_scale = 1,
    .iter_scale = 1,
    .batch_scale = 1,
};
static BENCH_RUNTIME_UNUSED uint64_t bench_ps_per_op(uint64_t elapsed_ns,
                                                     uint64_t iterations_per_batch) {
    if (iterations_per_batch == 0) {
        return 0;
    }
    return u128_low(u128_div_u64(u128_mul_u64(elapsed_ns, 1000ull), iterations_per_batch));
}
#define BENCH_DO_NOT_OPTIMIZE(value) COMPILER_DO_NOT_OPTIMIZE(value)
#define BENCH_CLOBBER_MEMORY() COMPILER_CLOBBER_MEMORY()
static BENCH_RUNTIME_UNUSED uint64_t bench_scale_count(uint64_t count, uint64_t scale) {
    if (scale == 0) {
        return count;
    }
    if (count > ((uint64_t)-1) / scale) {
        return (uint64_t)-1;
    }
    return count * scale;
}
static BENCH_RUNTIME_UNUSED bench_result bench_result_from_samples(const char *name,
                                                                   uint64_t warm_count,
                                                                   uint64_t iterations_per_batch,
                                                                   uint64_t batch_count,
                                                                   uint64_t total_counted_ns,
                                                                   uint64_t *samples,
                                                                   int *kept) {
    bench_result result = {0};
    uint64_t kept_count = 0;

    (void)u64_mark_outliers_stddev(samples, kept, batch_count, bench_config.outlier_sigma);

    result.name = name;
    result.warm_count = warm_count;
    result.iterations_per_batch = iterations_per_batch;
    result.batch_count = batch_count;
    result.total_counted_us = total_counted_ns / 1000ull;
    result.mean_ps_per_op = u64_mean_kept(samples, kept, batch_count, &kept_count);
    result.mode_ps_per_op = u64_mode_kept(samples, kept, batch_count);
    result.stddev_ps_per_op = u64_stddev_kept(samples, kept, batch_count, result.mean_ps_per_op);
    result.kept_count = kept_count;
    result.cv_ppm = result.mean_ps_per_op == 0
                        ? 1000000ull
                        : (uint64_t)(((double)result.stddev_ps_per_op * 1000000.0 /
                                      (double)result.mean_ps_per_op) +
                                     0.5);
    result.reliable = result.kept_count >= 3 && result.cv_ppm <= 50000ull;
    return result;
}
#define BENCH_BODY(...) __VA_ARGS__
#if defined(BENCH_ENABLE) && BENCH_ENABLE
#define BENCH(bench_name,                                                                          \
              bench_warm,                                                                          \
              bench_iterations,                                                                    \
              bench_batches,                                                                       \
              setup_block,                                                                         \
              sample_block,                                                                        \
              teardown_block)                                                                      \
    static bench_result bench_##bench_name(void) {                                                 \
        uint64_t bench_warm_count_ =                                                               \
            bench_scale_count((uint64_t)(bench_warm), bench_config.warm_scale);                    \
        uint64_t bench_iterations_per_batch_ =                                                     \
            bench_scale_count((uint64_t)(bench_iterations), bench_config.iter_scale);              \
        uint64_t bench_batch_count_ =                                                              \
            bench_scale_count((uint64_t)(bench_batches), bench_config.batch_scale);                \
        if (!bench_iterations_per_batch_ || !bench_batch_count_ ||                                \
            bench_batch_count_ > BENCH_MAX_BATCHES ||                                               \
            bench_iterations_per_batch_ > (UINT64_MAX - bench_warm_count_) / bench_batch_count_)   \
            return (bench_result){0};                                                              \
        uint64_t bench_total_counted_ns_ = 0;                                                      \
        uint64_t bench_i_;                                                                         \
        uint64_t bench_batch_i_;                                                                   \
        uint64_t bench_samples_[bench_batch_count_];                                                \
        int bench_kept_[bench_batch_count_];                                                        \
        int bench_timing_ok_ = 1;                                                                   \
                                                                                                   \
        setup_block for (bench_i_ = 0; bench_i_ < bench_warm_count_; bench_i_++) { sample_block }  \
        for (bench_batch_i_ = 0; bench_batch_i_ < bench_batch_count_; bench_batch_i_++) {          \
            uint64_t bench_start_ns_ = clock_now_ns();                                             \
            uint64_t bench_end_ns_;                                                                \
                                                                                                   \
            for (bench_i_ = 0; bench_i_ < bench_iterations_per_batch_; bench_i_++) {               \
                sample_block                                                                       \
            }                                                                                      \
            bench_end_ns_ = clock_now_ns();                                                        \
            if (!bench_start_ns_ || bench_end_ns_ < bench_start_ns_ ||                             \
                bench_end_ns_ - bench_start_ns_ > UINT64_MAX - bench_total_counted_ns_) {           \
                bench_timing_ok_ = 0;                                                               \
                break;                                                                             \
            }                                                                                      \
            bench_samples_[bench_batch_i_] = bench_end_ns_ - bench_start_ns_;                      \
            bench_total_counted_ns_ += bench_samples_[bench_batch_i_];                             \
            bench_samples_[bench_batch_i_] =                                                       \
                bench_ps_per_op(bench_samples_[bench_batch_i_], bench_iterations_per_batch_);      \
            bench_kept_[bench_batch_i_] = 1;                                                       \
        }                                                                                          \
        teardown_block                                                                             \
        if (!bench_timing_ok_) return (bench_result){0};                                             \
                                                                                                   \
            return bench_result_from_samples(#bench_name,                                          \
                                             bench_warm_count_,                                    \
                                             bench_iterations_per_batch_,                          \
                                             bench_batch_count_,                                   \
                                             bench_total_counted_ns_,                              \
                                             bench_samples_,                                       \
                                             bench_kept_);                                         \
    }
#else
#define BENCH(bench_name,                                                                          \
              bench_warm,                                                                          \
              bench_iterations,                                                                    \
              bench_batches,                                                                       \
              setup_block,                                                                         \
              sample_block,                                                                        \
              teardown_block)
#endif
/* Generator translation units may define BENCH_GENERATED_PREAMBLE (source emitted
   before bench includes) and BENCH_GENERATED_INCLUDE_PREFIX (path from generated
   runner to bench files) as C string literals. Both default to empty. */
#ifdef BENCH_GENERATOR
#ifndef BENCH_GENERATED_PREAMBLE
#define BENCH_GENERATED_PREAMBLE ""
#endif
#ifndef BENCH_GENERATED_INCLUDE_PREFIX
#define BENCH_GENERATED_INCLUDE_PREFIX ""
#endif
#define BENCH_GENERATE_DIR(root_dir) BENCH_GENERATE_DIRS(root_dir)
#define BENCH_GENERATE_MAIN(paths, directories)                                                    \
    int main(void) {                                                                               \
        static u8 backing[GENERATOR_BACKING_SIZE];                                                 \
        return bench_generate(stdout,                                                              \
                              arena_from_buffer(backing, sizeof(backing)),                         \
                              paths,                                                               \
                              directories);                                                        \
    }
#define BENCH_GENERATE_DIRS(...)                                                                   \
    static const char *bench_generate_paths_[] = {__VA_ARGS__, NULL};                              \
    BENCH_GENERATE_MAIN(bench_generate_paths_, 1)
#define BENCH_GENERATE_FILES(...)                                                                  \
    static const char *bench_generate_paths_[] = {__VA_ARGS__, NULL};                              \
    BENCH_GENERATE_MAIN(bench_generate_paths_, 0)
static int bench_generate(FILE *out, arena *storage, const char *const *paths, int directories);
static int bench_write_runs(FILE *out, const generator_declaration *declarations, size_t count) {
    size_t i;
    int wrote_bench_block = 0;
    for (i = 0; i < count; i++) {
        const char *path = declarations[i].source;
        const char *name = declarations[i].name;
        if (i && path != declarations[i - 1].source) {
            fputs("    }\n", out);
            wrote_bench_block = 0;
        }
        if (!wrote_bench_block) {
            fprintf(out, "    {\n");
            fprintf(out, "        int source_printed_ = 0;\n");
            wrote_bench_block = 1;
        }
        fprintf(out, "        if (bench_name_matches(filter, \"%s\")) {\n", name);
        fprintf(out, "            bench_result bench_result_ = bench_%s();\n", name);
        fprintf(out, "            if (!bench_result_.name) {\n"
                     "                fputs(\"invalid workload or failed timing: %s\\n\", stderr);\n"
                     "                return 1;\n            }\n", name);
        fprintf(out, "            char mean_buffer_[32];\n");
        fprintf(out, "            char mode_buffer_[32];\n");
        fprintf(out, "            char stddev_buffer_[32];\n");
        fprintf(out, "            char total_buffer_[32];\n");
        fprintf(out,
                "            duration_unit stat_unit_ = "
                "duration_unit_for_ps(bench_result_.mean_ps_per_op);\n");
        fprintf(out, "            benches_run++;\n");
        fprintf(out, "            if (!tsv && !source_printed_) {\n");
        fputs("                fprintf(stdout, \"%s\\n\", ", out);
        generator_write_literal(out, "", path);
        fputs(");\n", out);
        fprintf(out, "                source_printed_ = 1;\n");
        fprintf(out, "            }\n");
        fprintf(out,
                "            duration_format_in_unit(mean_buffer_, sizeof(mean_buffer_), "
                "bench_result_.mean_ps_per_op, stat_unit_);\n");
        fprintf(out,
                "            duration_format_in_unit(mode_buffer_, sizeof(mode_buffer_), "
                "bench_result_.mode_ps_per_op, stat_unit_);\n");
        fprintf(out,
                "            duration_format_in_unit(stddev_buffer_, sizeof(stddev_buffer_), "
                "bench_result_.stddev_ps_per_op, stat_unit_);\n");
        fprintf(out, "            if (tsv) {\n");
        fputs("                if (!bench_write_tsv_result(stdout, bench_config_name, ", out);
        generator_write_literal(out, "", path);
        fputs(", bench_result_)) {\n", out);
        fprintf(out, "                    return 1;\n");
        fprintf(out, "                }\n");
        fprintf(out, "            } else if (verbose) {\n");
        fprintf(out,
                "                duration_format_ps(total_buffer_, sizeof(total_buffer_), "
                "bench_result_.total_counted_us * 1000000ull);\n");
        fprintf(out,
                "                fprintf(stdout, \"  %s: mean=%%s mode=%%s stddev=%%s "
                "total=%%s warm=%%llu iter/batch=%%llu batches=%%llu kept=%%llu reliable=%%d "
                "cv_ppm=%%llu\\n\",\n",
                name);
        fprintf(out, "                        mean_buffer_,\n");
        fprintf(out, "                        mode_buffer_,\n");
        fprintf(out, "                        stddev_buffer_,\n");
        fprintf(out, "                        total_buffer_,\n");
        fprintf(out, "                        (unsigned long long)bench_result_.warm_count,\n");
        fprintf(out,
                "                        (unsigned long "
                "long)bench_result_.iterations_per_batch,\n");
        fprintf(out, "                        (unsigned long long)bench_result_.batch_count,\n");
        fprintf(out, "                        (unsigned long long)bench_result_.kept_count,\n");
        fprintf(out, "                        bench_result_.reliable,\n");
        fprintf(out, "                        (unsigned long long)bench_result_.cv_ppm);\n");
        fprintf(out, "            } else {\n");
        fprintf(out,
                "                fprintf(stdout, \"  %s: mean=%%s mode=%%s stddev=%%s\\n\",\n",
                name);
        fprintf(out, "                        mean_buffer_,\n");
        fprintf(out, "                        mode_buffer_,\n");
        fprintf(out, "                        stddev_buffer_);\n");
        fprintf(out, "            }\n");
        fprintf(out, "        }\n");
    }
    if (wrote_bench_block)
        fputs("    }\n", out);
    return !ferror(out);
}
static int bench_write_generated_runner(FILE *out,
                                        const generator_declaration *declarations,
                                        size_t bench_count) {
    fprintf(out, "\nstatic int bench_name_matches(const char *filter, const char *name) {\n");
    fprintf(out, "    if (filter == NULL || filter[0] == '\\0') {\n");
    fprintf(out, "        return 1;\n");
    fprintf(out, "    }\n");
    fprintf(out, "    return strstr(name, filter) != NULL;\n");
    fprintf(out, "}\n");
    fprintf(out,
            "\nstatic int bench_write_tsv_result(FILE *out, const char *config, const char "
            "*source, bench_result result) {\n");
    fprintf(out, "    u8 buffer[4096] = {0};\n");
    fprintf(out, "    arena *backing = arena_from_buffer(buffer, sizeof(buffer));\n");
    fprintf(out, "    string_builder builder = { .arena = backing };\n");
    fprintf(out, "    string_result row;\n\n");
    fprintf(out, "    if (tsv_write_cstr_field(&builder, \"bench\") != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_cstr_field(&builder, config) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_cstr_field(&builder, source) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_cstr_field(&builder, result.name) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(
        out,
        "            tsv_write_u64_field(&builder, result.mean_ps_per_op) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.stddev_ps_per_op) != arena_error_ok "
            "||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_u64_field(&builder, result.cv_ppm) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.batch_count) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.kept_count) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.reliable ? 1u : 0u) != "
            "arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.total_counted_us) != arena_error_ok "
            "||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.warm_count) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.iterations_per_batch) != "
            "arena_error_ok ||\n");
    fprintf(out, "            tsv_write_separator(&builder) != arena_error_ok ||\n");
    fprintf(out,
            "            tsv_write_u64_field(&builder, result.batch_count) != arena_error_ok ||\n");
    fprintf(out, "            tsv_write_record_end(&builder) != arena_error_ok) {\n");
    fprintf(out, "        return 0;\n");
    fprintf(out, "    }\n");
    fprintf(out, "    row = string_from_string_builder(&builder);\n");
    fprintf(out, "    if (row.error != arena_error_ok) {\n");
    fprintf(out, "        return 0;\n");
    fprintf(out, "    }\n");
    fprintf(out, "    return fwrite(row.value.data, 1, row.value.len, out) == row.value.len;\n");
    fprintf(out, "}\n");
    fprintf(out, "\nint main(int argc, char **argv) {\n");
    fprintf(out, "    const char *filter = getenv(\"BENCH_FILTER\");\n");
    fprintf(out, "    const char *bench_config_name = getenv(\"BENCH_CONFIG\");\n");
    fprintf(out, "    u64 benches_run = 0;\n");
    fprintf(out, "    int verbose = argv_has_flag(argc, argv, \"-verbose\");\n");
    fprintf(out, "    int tsv = argv_has_flag(argc, argv, \"-tsv\");\n");
    fprintf(out, "    int arg_i;\n\n");
    fprintf(out, "    if (bench_config_name == NULL) {\n");
    fprintf(out, "        bench_config_name = \"default\";\n");
    fprintf(out, "    }\n");
    fprintf(out, "    for (arg_i = 1; arg_i < argc; arg_i++) {\n");
    fputs("        const char *option = argv[arg_i];\n"
          "        uint64_t *scale = !strcmp(option, \"-warm-scale\") ? &bench_config.warm_scale :\n"
          "                          !strcmp(option, \"-iter-scale\") ? &bench_config.iter_scale :\n"
          "                          !strcmp(option, \"-batch-scale\") ? &bench_config.batch_scale : NULL;\n"
          "        if (scale) {\n"
          "            if (++arg_i == argc || number_parse_u64(string_view_from_cstr(argv[arg_i]), scale) != number_error_ok) {\n"
          "                fprintf(stderr, \"invalid value for %s\\n\", option);\n"
          "                return 1;\n"
          "            }\n"
          "        } else if (!strcmp(option, \"-outlier-sigma\")) {\n"
          "            char *end;\n"
          "            if (++arg_i == argc) { fputs(\"missing -outlier-sigma value\\n\", stderr); return 1; }\n"
          "            errno = 0;\n"
          "            double value = strtod(argv[arg_i], &end);\n"
          "            if (end == argv[arg_i] || *end || errno || !(value >= 0 && value <= DBL_MAX)) {\n"
          "                fputs(\"invalid -outlier-sigma value\\n\", stderr); return 1;\n"
          "            }\n"
          "            bench_config.outlier_sigma = value;\n"
          "        } else if (strcmp(option, \"-verbose\") && strcmp(option, \"-tsv\")) {\n"
          "            if (*option == '-') { fprintf(stderr, \"unknown benchmark option: %s\\n\", option); return 1; }\n"
          "            filter = option;\n"
          "        }\n", out);
    fprintf(out, "    }\n\n");
    fprintf(out, "    if (tsv) {\n");
    fprintf(out,
            "        fprintf(stdout, "
            "\"kind\tconfig\tsource\tname\tmean_ps\tstddev_ps\tcv_"
            "ppm\tsamples\tkept\treliable\ttotal_us\twarm\titerations_per_batch\tbatches\\n\");\n");
    fprintf(out, "    } else {\n");
    fprintf(out,
            "        fprintf(stdout, \"running %llu benches\\n\\n\");\n",
            (unsigned long long)bench_count);
    fprintf(out, "    }\n");
    fprintf(out, "\n");
    if (!bench_write_runs(out, declarations, bench_count))
        return 0;
    fprintf(out, "\n    if (benches_run == 0) {\n");
    fprintf(out, "        fprintf(stderr, \"no benches matched filter\\n\");\n");
    fprintf(out, "        return 1;\n");
    fprintf(out, "    }\n\n");
    fprintf(out, "    if (!tsv) {\n");
    fprintf(
        out,
        "        fprintf(stdout, \"\\n%%llu benches ran\\n\", (unsigned long long)benches_run);\n");
    fprintf(out, "    }\n");
    fprintf(out, "    return fflush(stdout) || ferror(stdout) ? 1 : 0;\n");
    fprintf(out, "}\n");
    return 1;
}
static int bench_generate(FILE *out, arena *storage, const char *const *paths, int directories) {
    generator_declaration *declarations;
    size_t count, i;
    if (generator_collect(storage, paths, directories, "BENCH(", &declarations, &count))
        return 1;
    if (!count) {
        fprintf(stderr, "no benches found in selected inputs\n");
        return 1;
    }
    fputs("#include \"base.h\"\n", out);
    fputs(BENCH_GENERATED_PREAMBLE, out);
    fputs("#define BENCH_ENABLE 1\n#include \"bench.h\"\n", out);
    for (i = 0; i < count; i++) {
        if (i && declarations[i].source == declarations[i - 1].source)
            continue;
        if (!generator_write_include(out, BENCH_GENERATED_INCLUDE_PREFIX, declarations[i].source))
            return 1;
    }
    if (!bench_write_generated_runner(out, declarations, count) || ferror(out) || fflush(out)) {
        fprintf(stderr, "failed to write generated benchmark runner\n");
        return 1;
    }
    return 0;
}
#endif
#endif
