#define _POSIX_C_SOURCE 200809L

#include "mq_wots.h"
#include "mq_wots_params.h"
#include "randombytes.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEFAULT_ITERATIONS 500u

typedef enum {
    BENCH_MODE_COMPRESSED = 0,
    BENCH_MODE_UNCOMPRESSED = 1
} bench_mode;

static uint64_t read_cycles(void)
{
    unsigned int lo;
    unsigned int hi;
    __asm__ __volatile__("lfence; rdtsc" : "=a"(lo), "=d"(hi) :: "memory");
    return ((uint64_t)hi << 32) | lo;
}

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int is_decimal_number(const char *s)
{
    if (s == NULL || *s == '\0') {
        return 0;
    }
    while (*s != '\0') {
        if (!isdigit((unsigned char)*s)) {
            return 0;
        }
        s++;
    }
    return 1;
}

static const char *mode_name(bench_mode mode)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? "uncompressed_coefficients" : "compressed_seed";
}

static const char *mode_coefficient_material(bench_mode mode)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? "full_coefficients" : "public_seed";
}

static const char *yes_no(int value)
{
    return value ? "yes" : "no";
}

static size_t public_key_bytes_for_mode(const mq_wots_params *params, bench_mode mode)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? mq_wots_public_key_bytes_uncompressed(params)
                                           : mq_wots_public_key_bytes(params);
}

static unsigned int public_key_seed_bytes_for_mode(const mq_wots_params *params, bench_mode mode)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? 0u : params->key_seed_bytes;
}

static int keygen_for_mode(bench_mode mode,
                           mq_wots_params *params,
                           unsigned char *pk,
                           unsigned char *sk)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? mq_wots_keygen_uncompressed(params, pk, sk)
                                           : mq_wots_keygen(params, pk, sk);
}

static int sign_for_mode(bench_mode mode,
                         mq_wots_params *params,
                         const unsigned char *pk,
                         const unsigned char *sk,
                         const unsigned char msg[MQ_WOTS_MSG_BYTES],
                         unsigned char *sig)
{
    return mode == BENCH_MODE_UNCOMPRESSED ? mq_wots_sign_uncompressed(params, pk, sk, msg, sig)
                                           : mq_wots_sign(params, pk, sk, msg, sig);
}

static int verify_for_mode(bench_mode mode,
                           mq_wots_params *params,
                           const unsigned char *pk,
                           const unsigned char *sig,
                           const unsigned char msg[MQ_WOTS_MSG_BYTES])
{
    return mode == BENCH_MODE_UNCOMPRESSED ? mq_wots_verify_uncompressed(params, pk, sig, msg)
                                           : mq_wots_verify(params, pk, sig, msg);
}

static void print_param_list(void)
{
    size_t count;
    const mq_wots_param_def *defs = mq_wots_param_defs(&count);

    printf("Supported MQ-W-OTS+ parameter sets:\n");
    printf("  %-22s %-12s %-4s %-8s %-8s %-8s %-14s %-16s\n",
           "name", "oid", "q", "m", "n", "F-bytes", "pk-compressed", "pk-uncompressed");
    for (size_t i = 0; i < count; i++) {
        mq_wots_params params;
        if (mq_wots_params_from_name(&params, defs[i].name) != 0) {
            continue;
        }
        printf("  %-22s 0x%08" PRIx32 " %-4u %-8u %-8u %-8u %-14zu %-16zu\n",
               params.name,
               params.oid,
               params.q,
               params.mq_equations,
               params.mq_variables,
               params.f_output_bytes,
               mq_wots_public_key_bytes(&params),
               mq_wots_public_key_bytes_uncompressed(&params));
        mq_wots_params_free(&params);
    }
}

static int allocate_buffers(const mq_wots_params *params,
                            bench_mode mode,
                            unsigned char **pk,
                            unsigned char **sk,
                            unsigned char **sig,
                            unsigned char **msg)
{
    *pk = (unsigned char *)malloc(public_key_bytes_for_mode(params, mode));
    *sk = (unsigned char *)malloc(mq_wots_secret_key_bytes(params));
    *sig = (unsigned char *)malloc(mq_wots_signature_bytes(params));
    *msg = (unsigned char *)malloc(MQ_WOTS_MSG_BYTES);

    if (*pk == NULL || *sk == NULL || *sig == NULL || *msg == NULL) {
        free(*pk);
        free(*sk);
        free(*sig);
        free(*msg);
        *pk = NULL;
        *sk = NULL;
        *sig = NULL;
        *msg = NULL;
        return -1;
    }
    return 0;
}

static void free_buffers(unsigned char *pk,
                         unsigned char *sk,
                         unsigned char *sig,
                         unsigned char *msg)
{
    free(pk);
    free(sk);
    free(sig);
    free(msg);
}

static int run_one_benchmark(const char *name, unsigned int iterations, bench_mode mode)
{
    mq_wots_params signer_params;
    mq_wots_params verifier_params;
    unsigned char *pk = NULL;
    unsigned char *sk = NULL;
    unsigned char *sig = NULL;
    unsigned char *msg = NULL;
    uint64_t total_keygen_cycles = 0;
    uint64_t total_sign_cycles = 0;
    uint64_t total_verify_cycles = 0;
    uint64_t total_keygen_ns = 0;
    uint64_t total_sign_ns = 0;
    uint64_t total_verify_ns = 0;

    if (mq_wots_params_from_name(&signer_params, name) != 0) {
        fprintf(stderr, "Unknown parameter set: %s\n", name);
        return -1;
    }

    if (mq_wots_params_from_name(&verifier_params, name) != 0) {
        fprintf(stderr, "Could not initialize verifier parameters: %s\n", name);
        mq_wots_params_free(&signer_params);
        return -1;
    }

    if (allocate_buffers(&signer_params, mode, &pk, &sk, &sig, &msg) != 0) {
        fprintf(stderr, "Allocation failed for parameter set %s, mode %s\n", name, mode_name(mode));
        mq_wots_params_free(&signer_params);
        mq_wots_params_free(&verifier_params);
        return -1;
    }

    for (unsigned int i = 0; i < 3; i++) {
        if (randombytes(msg, MQ_WOTS_MSG_BYTES) != 0 ||
            keygen_for_mode(mode, &signer_params, pk, sk) != 0 ||
            sign_for_mode(mode, &signer_params, pk, sk, msg, sig) != 0 ||
            verify_for_mode(mode, &verifier_params, pk, sig, msg) != 0) {
            fprintf(stderr, "Warm-up failed for parameter set %s, mode %s\n", name, mode_name(mode));
            free_buffers(pk, sk, sig, msg);
            mq_wots_params_free(&signer_params);
            mq_wots_params_free(&verifier_params);
            return -1;
        }
    }

    for (unsigned int i = 0; i < iterations; i++) {
        uint64_t c0;
        uint64_t c1;
        uint64_t t0;
        uint64_t t1;

        if (randombytes(msg, MQ_WOTS_MSG_BYTES) != 0) {
            fprintf(stderr, "Random message generation failed\n");
            free_buffers(pk, sk, sig, msg);
            mq_wots_params_free(&signer_params);
            mq_wots_params_free(&verifier_params);
            return -1;
        }

        c0 = read_cycles();
        t0 = now_ns();
        if (keygen_for_mode(mode, &signer_params, pk, sk) != 0) {
            fprintf(stderr, "Key generation failed for parameter set %s, mode %s\n", name, mode_name(mode));
            free_buffers(pk, sk, sig, msg);
            mq_wots_params_free(&signer_params);
            mq_wots_params_free(&verifier_params);
            return -1;
        }
        t1 = now_ns();
        c1 = read_cycles();
        total_keygen_cycles += c1 - c0;
        total_keygen_ns += t1 - t0;

        c0 = read_cycles();
        t0 = now_ns();
        if (sign_for_mode(mode, &signer_params, pk, sk, msg, sig) != 0) {
            fprintf(stderr, "Signing failed for parameter set %s, mode %s\n", name, mode_name(mode));
            free_buffers(pk, sk, sig, msg);
            mq_wots_params_free(&signer_params);
            mq_wots_params_free(&verifier_params);
            return -1;
        }
        t1 = now_ns();
        c1 = read_cycles();
        total_sign_cycles += c1 - c0;
        total_sign_ns += t1 - t0;

        c0 = read_cycles();
        t0 = now_ns();
        if (verify_for_mode(mode, &verifier_params, pk, sig, msg) != 0) {
            fprintf(stderr, "Verification failed at iteration %u for parameter set %s, mode %s\n",
                    i, name, mode_name(mode));
            free_buffers(pk, sk, sig, msg);
            mq_wots_params_free(&signer_params);
            mq_wots_params_free(&verifier_params);
            return -1;
        }
        t1 = now_ns();
        c1 = read_cycles();
        total_verify_cycles += c1 - c0;
        total_verify_ns += t1 - t0;
    }

    printf("MQ-W-OTS+ performance result\n");
    printf("parameter_set: %s\n", signer_params.name);
    printf("oid: 0x%08" PRIx32 "\n", signer_params.oid);
    printf("public_key_mode: %s\n", mode_name(mode));
    printf("coefficient_key_material: %s\n", mode_coefficient_material(mode));
    printf("mq_function: %s\n", mq_wots_func_name(signer_params.func));
    printf("equations_m: %zu\n", mq_wots_equation_count(&signer_params));
    printf("variables_n: %zu\n", mq_wots_variable_count(&signer_params));
    printf("f_output_bytes: %zu\n", mq_wots_output_bytes(&signer_params));
    printf("q: %u\n", signer_params.q);
    printf("key_seed_bytes: %u\n", public_key_seed_bytes_for_mode(&signer_params, mode));
    printf("wots_w: %u\n", signer_params.wots_w);
    printf("wots_len: %u\n", signer_params.wots_len);
    printf("mq_coefficient_bytes: %zu\n", signer_params.mq_coef_bytes);
    printf("public_key_bytes: %zu\n", public_key_bytes_for_mode(&signer_params, mode));
    printf("secret_key_bytes: %zu\n", mq_wots_secret_key_bytes(&signer_params));
    printf("signature_bytes: %zu\n", mq_wots_signature_bytes(&signer_params));
    printf("iterations: %u\n", iterations);
    printf("coefficient_expansion_in_keygen: %s\n", yes_no(mode == BENCH_MODE_COMPRESSED));
    printf("coefficient_expansion_in_sign: no\n");
    printf("coefficient_expansion_in_verify: %s\n", yes_no(mode == BENCH_MODE_COMPRESSED));
    printf("avg_keygen_cycles: %" PRIu64 "\n", total_keygen_cycles / iterations);
    printf("avg_sign_cycles: %" PRIu64 "\n", total_sign_cycles / iterations);
    printf("avg_verify_cycles: %" PRIu64 "\n", total_verify_cycles / iterations);
    printf("avg_keygen_us: %.3f\n", (double)total_keygen_ns / (double)iterations / 1000.0);
    printf("avg_sign_us: %.3f\n", (double)total_sign_ns / (double)iterations / 1000.0);
    printf("avg_verify_us: %.3f\n", (double)total_verify_ns / (double)iterations / 1000.0);
    printf("verification: ok\n");
    printf("\n");

    free_buffers(pk, sk, sig, msg);
    mq_wots_params_free(&signer_params);
    mq_wots_params_free(&verifier_params);
    return 0;
}

static void print_usage(const char *program)
{
    printf("Usage:\n");
    printf("  %s\n", program);
    printf("  %s [parameter-set] [iterations]\n", program);
    printf("  %s --all [iterations]\n", program);
    printf("  %s --compressed [parameter-set|--all] [iterations]\n", program);
    printf("  %s --uncompressed [parameter-set|--all] [iterations]\n", program);
    printf("  %s --both [parameter-set|--all] [iterations]\n", program);
    printf("  %s --list\n", program);
    printf("\n");
    printf("Default: %s --compressed --all %u\n", program, DEFAULT_ITERATIONS);
}

static int run_all(unsigned int iterations, bench_mode mode)
{
    size_t count;
    const mq_wots_param_def *defs = mq_wots_param_defs(&count);

    for (size_t i = 0; i < count; i++) {
        if (run_one_benchmark(defs[i].name, iterations, mode) != 0) {
            return -1;
        }
    }
    return 0;
}

static int run_selection(const char *param_name, unsigned int iterations, bench_mode mode)
{
    if (param_name == NULL) {
        return run_all(iterations, mode);
    }
    return run_one_benchmark(param_name, iterations, mode);
}

static int run_selection_both_modes(const char *param_name, unsigned int iterations)
{
    if (run_selection(param_name, iterations, BENCH_MODE_COMPRESSED) != 0) {
        return -1;
    }
    return run_selection(param_name, iterations, BENCH_MODE_UNCOMPRESSED);
}

int main(int argc, char **argv)
{
    const char *param_name = NULL;
    unsigned int iterations = DEFAULT_ITERATIONS;
    bench_mode mode = BENCH_MODE_COMPRESSED;
    int both_modes = 0;
    int arg = 1;

    if (argc >= 2 && strcmp(argv[1], "--help") == 0) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "--list") == 0) {
        print_param_list();
        return 0;
    }

    if (argc >= 2 && strcmp(argv[1], "--compressed") == 0) {
        mode = BENCH_MODE_COMPRESSED;
        arg++;
    } else if (argc >= 2 && strcmp(argv[1], "--uncompressed") == 0) {
        mode = BENCH_MODE_UNCOMPRESSED;
        arg++;
    } else if (argc >= 2 && strcmp(argv[1], "--both") == 0) {
        both_modes = 1;
        arg++;
    }

    if (arg < argc && strcmp(argv[arg], "--list") == 0) {
        print_param_list();
        return 0;
    }

    if (arg >= argc) {
        return (both_modes ? run_selection_both_modes(NULL, iterations)
                           : run_selection(NULL, iterations, mode)) == 0 ? 0 : 1;
    }

    if (strcmp(argv[arg], "--all") == 0) {
        arg++;
        if (arg < argc) {
            if (!is_decimal_number(argv[arg])) {
                print_usage(argv[0]);
                return 1;
            }
            iterations = (unsigned int)strtoul(argv[arg], NULL, 10);
            arg++;
        }
        if (arg != argc) {
            print_usage(argv[0]);
            return 1;
        }
    } else if (is_decimal_number(argv[arg])) {
        iterations = (unsigned int)strtoul(argv[arg], NULL, 10);
        arg++;
        if (arg != argc) {
            print_usage(argv[0]);
            return 1;
        }
    } else {
        param_name = argv[arg];
        arg++;
        if (arg < argc) {
            if (!is_decimal_number(argv[arg])) {
                print_usage(argv[0]);
                return 1;
            }
            iterations = (unsigned int)strtoul(argv[arg], NULL, 10);
            arg++;
        }
        if (arg != argc) {
            print_usage(argv[0]);
            return 1;
        }
    }

    if (iterations == 0) {
        fprintf(stderr, "iterations must be greater than zero\n");
        return 1;
    }

    return (both_modes ? run_selection_both_modes(param_name, iterations)
                       : run_selection(param_name, iterations, mode)) == 0 ? 0 : 1;
}
