#ifndef MQ_WOTSPLUS_WOTS_H
#define MQ_WOTSPLUS_WOTS_H

#include "mq_wots_params.h"

int mq_wots_keygen(mq_wots_params *params, unsigned char *public_key, unsigned char *secret_key);

int mq_wots_keygen_uncompressed(mq_wots_params *params,
                                unsigned char *public_key,
                                unsigned char *secret_key);

int mq_wots_sign(mq_wots_params *params,
                 const unsigned char *public_key,
                 const unsigned char *secret_key,
                 const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                 unsigned char *signature);

int mq_wots_sign_uncompressed(mq_wots_params *params,
                              const unsigned char *public_key,
                              const unsigned char *secret_key,
                              const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                              unsigned char *signature);

int mq_wots_pk_from_sig(mq_wots_params *params,
                        const unsigned char *public_key,
                        const unsigned char *signature,
                        const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                        unsigned char *derived_public_chains);

int mq_wots_pk_from_sig_uncompressed(mq_wots_params *params,
                                     const unsigned char *public_key,
                                     const unsigned char *signature,
                                     const unsigned char message_digest[MQ_WOTS_MSG_BYTES],
                                     unsigned char *derived_public_chains);

int mq_wots_verify(mq_wots_params *params,
                   const unsigned char *public_key,
                   const unsigned char *signature,
                   const unsigned char message_digest[MQ_WOTS_MSG_BYTES]);

int mq_wots_verify_uncompressed(mq_wots_params *params,
                                const unsigned char *public_key,
                                const unsigned char *signature,
                                const unsigned char message_digest[MQ_WOTS_MSG_BYTES]);

#endif
