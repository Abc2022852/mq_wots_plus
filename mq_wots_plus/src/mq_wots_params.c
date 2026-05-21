#include "mq_wots_params.h"

#include <stdlib.h>
#include <string.h>

/* Local OIDs for this MQ-W-OTS+ implementation. */
static const mq_wots_param_def PARAM_DEFS[] = {
    {"MQ2-M256-N256-F32",    0x4d510001u, MQ_WOTS_FUNC_MQ2,   256u, 256u, 32u, MQ_WOTS_KEY_SEED_BYTES},
    {"MQ2-M248-N248-F31",    0x4d510002u, MQ_WOTS_FUNC_MQ2,   248u, 248u, 31u, MQ_WOTS_KEY_SEED_BYTES},
    {"MQ4-M136-N136-F34",    0x4d510003u, MQ_WOTS_FUNC_MQ4,   136u, 136u, 34u, MQ_WOTS_KEY_SEED_BYTES},
    {"MQ16-M96-N96-F48",     0x4d510004u, MQ_WOTS_FUNC_MQ16,   96u,  96u, 48u, MQ_WOTS_KEY_SEED_BYTES},
    {"MQ256-M88-N88-F88",    0x4d510005u, MQ_WOTS_FUNC_MQ256,  88u,  88u, 88u, MQ_WOTS_KEY_SEED_BYTES}
};

const mq_wots_param_def *mq_wots_param_defs(size_t *count)
{
    if (count != NULL) {
        *count = sizeof(PARAM_DEFS) / sizeof(PARAM_DEFS[0]);
    }
    return PARAM_DEFS;
}

const char *mq_wots_func_name(unsigned int func)
{
    switch (func) {
    case MQ_WOTS_FUNC_MQ2:
        return "MQ2";
    case MQ_WOTS_FUNC_MQ4:
        return "MQ4";
    case MQ_WOTS_FUNC_MQ16:
        return "MQ16";
    case MQ_WOTS_FUNC_MQ256:
        return "MQ256";
    default:
        return "UNKNOWN";
    }
}

static int set_field_sizes(mq_wots_params *params)
{
    size_t variables;
    size_t equations;
    size_t quadratic_terms;
    size_t quadratic_coeffs;
    size_t linear_coeffs;
    size_t constant_coeffs;
    size_t packed_output_bytes;

    switch (params->func) {
    case MQ_WOTS_FUNC_MQ2:
        params->q = 2;
        params->q_bits = 1;
        break;
    case MQ_WOTS_FUNC_MQ4:
        params->q = 4;
        params->q_bits = 2;
        break;
    case MQ_WOTS_FUNC_MQ16:
        params->q = 16;
        params->q_bits = 4;
        break;
    case MQ_WOTS_FUNC_MQ256:
        params->q = 256;
        params->q_bits = 8;
        break;
    default:
        return -1;
    }

    variables = params->mq_variables;
    equations = params->mq_equations;
    packed_output_bytes = ((size_t)params->mq_equations * params->q_bits + 7u) / 8u;
    if (packed_output_bytes != params->f_output_bytes) {
        return -1;
    }

    quadratic_terms = variables * (variables + 1u) / 2u;
    quadratic_coeffs = equations * quadratic_terms;
    linear_coeffs = equations * variables;
    constant_coeffs = equations;

    params->trimat_bytes = (quadratic_coeffs * params->q_bits + 7u) / 8u;
    params->linterm_bytes = (linear_coeffs * params->q_bits + 7u) / 8u;
    params->conterm_bytes = (constant_coeffs * params->q_bits + 7u) / 8u;
    params->mq_coef_bytes = params->trimat_bytes + params->linterm_bytes + params->conterm_bytes;

    return 0;
}

static int initialize_from_def(mq_wots_params *params, const mq_wots_param_def *def)
{
    if (params == NULL || def == NULL) {
        return -1;
    }
    if (def->key_seed_bytes > MQ_WOTS_MAX_KEY_SEED_BYTES) {
        return -1;
    }

    memset(params, 0, sizeof(*params));
    params->name = def->name;
    params->oid = def->oid;
    params->func = def->func;
    params->mq_variables = def->mq_variables;
    params->mq_equations = def->mq_equations;
    params->f_output_bytes = def->f_output_bytes;
    params->key_seed_bytes = def->key_seed_bytes;
    params->wots_w = MQ_WOTS_W;
    params->wots_log_w = MQ_WOTS_LOG_W;
    params->wots_len1 = 8u * MQ_WOTS_MSG_BYTES / MQ_WOTS_LOG_W;
    params->wots_len2 = 3u;
    params->wots_len = params->wots_len1 + params->wots_len2;

    if (set_field_sizes(params) != 0) {
        return -1;
    }

    params->mq_coef = (unsigned char *)malloc(params->mq_coef_bytes);
    if (params->mq_coef == NULL && params->mq_coef_bytes != 0) {
        return -1;
    }
    params->trimat = params->mq_coef;
    params->linitem = params->trimat + params->trimat_bytes;
    params->conitem = params->linitem + params->linterm_bytes;
    params->coefficients_ready = 0;
    params->coefficient_mode = MQ_WOTS_COEFF_MODE_NONE;
    memset(params->coefficient_seed, 0, sizeof(params->coefficient_seed));
    return 0;
}

int mq_wots_params_from_name(mq_wots_params *params, const char *name)
{
    size_t count;
    const mq_wots_param_def *defs = mq_wots_param_defs(&count);

    if (name == NULL) {
        return -1;
    }

    for (size_t i = 0; i < count; i++) {
        if (strcmp(name, defs[i].name) == 0) {
            return initialize_from_def(params, &defs[i]);
        }
    }
    return -1;
}

int mq_wots_params_from_oid(mq_wots_params *params, uint32_t oid)
{
    size_t count;
    const mq_wots_param_def *defs = mq_wots_param_defs(&count);

    for (size_t i = 0; i < count; i++) {
        if (oid == defs[i].oid) {
            return initialize_from_def(params, &defs[i]);
        }
    }
    return -1;
}

void mq_wots_params_free(mq_wots_params *params)
{
    if (params == NULL) {
        return;
    }
    free(params->mq_coef);
    params->mq_coef = NULL;
    params->trimat = NULL;
    params->linitem = NULL;
    params->conitem = NULL;
    params->coefficients_ready = 0;
    params->coefficient_mode = MQ_WOTS_COEFF_MODE_NONE;
    memset(params->coefficient_seed, 0, sizeof(params->coefficient_seed));
}

size_t mq_wots_bitmask_bytes(const mq_wots_params *params)
{
    return (size_t)params->f_output_bytes * (params->wots_w - 1u);
}

size_t mq_wots_secret_key_bytes(const mq_wots_params *params)
{
    return (size_t)params->wots_len * params->f_output_bytes;
}

size_t mq_wots_signature_bytes(const mq_wots_params *params)
{
    return (size_t)params->wots_len * params->f_output_bytes;
}

size_t mq_wots_public_key_bytes(const mq_wots_params *params)
{
    return mq_wots_bitmask_bytes(params) + params->key_seed_bytes +
           (size_t)params->wots_len * params->f_output_bytes;
}

size_t mq_wots_public_key_bytes_uncompressed(const mq_wots_params *params)
{
    return mq_wots_bitmask_bytes(params) + params->mq_coef_bytes +
           (size_t)params->wots_len * params->f_output_bytes;
}

size_t mq_wots_variable_count(const mq_wots_params *params)
{
    return params->mq_variables;
}

size_t mq_wots_equation_count(const mq_wots_params *params)
{
    return params->mq_equations;
}

size_t mq_wots_output_bytes(const mq_wots_params *params)
{
    return params->f_output_bytes;
}
