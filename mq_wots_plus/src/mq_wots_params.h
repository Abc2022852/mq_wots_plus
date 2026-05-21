#ifndef MQ_WOTSPLUS_PARAMS_H
#define MQ_WOTSPLUS_PARAMS_H

#include <stddef.h>
#include <stdint.h>

#define MQ_WOTS_FUNC_MQ2 21u
#define MQ_WOTS_FUNC_MQ4 22u
#define MQ_WOTS_FUNC_MQ16 23u
#define MQ_WOTS_FUNC_MQ256 24u

#define MQ_WOTS_W 16u
#define MQ_WOTS_LOG_W 4u
#define MQ_WOTS_MSG_BYTES 32u
#define MQ_WOTS_KEY_SEED_BYTES 16u
#define MQ_WOTS_MAX_KEY_SEED_BYTES 16u

#define MQ_WOTS_COEFF_MODE_NONE 0
#define MQ_WOTS_COEFF_MODE_SEED 1
#define MQ_WOTS_COEFF_MODE_UNCOMPRESSED_PUBLIC_KEY 2

typedef struct {
    const char *name;
    uint32_t oid;
    unsigned int func;

    /* MQ map shape: F_q^variables -> F_q^equations. */
    unsigned int mq_variables;
    unsigned int mq_equations;
    unsigned int q;
    unsigned int q_bits;

    /* Number of bytes needed to store one MQ output and one WOTS+ chain value. */
    unsigned int f_output_bytes;

    /* Public seed used to expand the MQ coefficients. */
    unsigned int key_seed_bytes;

    unsigned int wots_w;
    unsigned int wots_log_w;
    unsigned int wots_len1;
    unsigned int wots_len2;
    unsigned int wots_len;

    size_t trimat_bytes;
    size_t linterm_bytes;
    size_t conterm_bytes;
    size_t mq_coef_bytes;
    unsigned char *mq_coef;
    unsigned char *trimat;
    unsigned char *linitem;
    unsigned char *conitem;

    int coefficients_ready;
    int coefficient_mode;
    unsigned char coefficient_seed[MQ_WOTS_MAX_KEY_SEED_BYTES];
} mq_wots_params;

typedef struct {
    const char *name;
    uint32_t oid;
    unsigned int func;
    unsigned int mq_variables;
    unsigned int mq_equations;
    unsigned int f_output_bytes;
    unsigned int key_seed_bytes;
} mq_wots_param_def;

const mq_wots_param_def *mq_wots_param_defs(size_t *count);
int mq_wots_params_from_name(mq_wots_params *params, const char *name);
int mq_wots_params_from_oid(mq_wots_params *params, uint32_t oid);
void mq_wots_params_free(mq_wots_params *params);
const char *mq_wots_func_name(unsigned int func);

size_t mq_wots_public_key_bytes(const mq_wots_params *params);
size_t mq_wots_public_key_bytes_uncompressed(const mq_wots_params *params);
size_t mq_wots_secret_key_bytes(const mq_wots_params *params);
size_t mq_wots_signature_bytes(const mq_wots_params *params);
size_t mq_wots_bitmask_bytes(const mq_wots_params *params);
size_t mq_wots_variable_count(const mq_wots_params *params);
size_t mq_wots_equation_count(const mq_wots_params *params);
size_t mq_wots_output_bytes(const mq_wots_params *params);

#endif
