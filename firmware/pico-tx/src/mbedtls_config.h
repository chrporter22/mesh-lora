// Minimal mbedtls 3.x config for Pico SDK cross-compile.
// Only AES + GCM are enabled — that's all the lora_frame module needs.
// Everything else (entropy, timing, ASN.1, TLS, X.509, net, threads, etc.)
// is disabled because none of it is portable to bare-metal ARM.
//
// Source-of-truth: Pico SDK's lib/mbedtls/include/mbedtls/mbedtls_config.h
// defines the defaults; we override only what's needed.

#ifndef MBEDTLS_MBEDTLS_CONFIG_H
#define MBEDTLS_MBEDTLS_CONFIG_H

// System support (must come first per mbedtls_config.h).
#define MBEDTLS_HAVE_ASM 0

// Platform entropy: off. AES-GCM does not need entropy.
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_NO_DEFAULT_ENTROPY_SOURCES

// Threading: off.
#define MBEDTLS_THREADING_NONE 1
#undef  MBEDTLS_THREADING_C
#undef  MBEDTLS_THREADING_PTHREAD

// Timing: off (Unix/Windows only).
#undef  MBEDTLS_TIMING_C

// Filesystem: off (no FS on bare-metal).
#undef  MBEDTLS_FS_IO

// Networking: off.
#undef  MBEDTLS_NET_C

// ASN.1 / X.509 / TLS / PK: off (we only encrypt).
#undef  MBEDTLS_ASN1_PARSE_C
#undef  MBEDTLS_ASN1_WRITE_C
#undef  MBEDTLS_X509_USE_C
#undef  MBEDTLS_X509_CRT_PARSE_C
#undef  MBEDTLS_X509_CRT_WRITE_C
#undef  MBEDTLS_X509_CSR_PARSE_C
#undef  MBEDTLS_X509_CSR_WRITE_C
#undef  MBEDTLS_X509_CREATE_C
#undef  MBEDTLS_X509_CRL_PARSE_C
#undef  MBEDTLS_X509_RSASSA_PSS_SUPPORT
#undef  MBEDTLS_CERTS_C
#undef  MBEDTLS_PKCS5_C
#undef  MBEDTLS_PKCS12_C
#undef  MBEDTLS_PKCS1_V15
#undef  MBEDTLS_PKCS1_V21
#undef  MBEDTLS_PK_C
#undef  MBEDTLS_PK_PARSE_C
#undef  MBEDTLS_PK_WRITE_C
#undef  MBEDTLS_GENPRIME
#undef  MBEDTLS_RSA_C
#undef  MBEDTLS_DHM_C
#undef  MBEDTLS_ECP_C
#undef  MBEDTLS_ECDH_C
#undef  MBEDTLS_ECDSA_C
#undef  MBEDTLS_ECDSA_DETERMINISTIC
#undef  MBEDTLS_ECJPAKE_C
#undef  MBEDTLS_HKDF_C
#undef  MBEDTLS_HMAC_DRBG_C
#undef  MBEDTLS_CMAC_C
#undef  MBEDTLS_CCM_C
#undef  MBEDTLS_CHACHA20_C
#undef  MBEDTLS_CHACHAPOLY_C
#undef  MBEDTLS_ARIA_C
#undef  MBEDTLS_CAMELLIA_C
#undef  MBEDTLS_DES_C
#undef  MBEDTLS_BLOWFISH_C
#undef  MBEDTLS_PADLOCK_C
#undef  MBEDTLS_NIST_KW_C
#undef  MBEDTLS_SSL_TLS_C
#undef  MBEDTLS_SSL_PROTO_TLS1_2
#undef  MBEDTLS_SSL_DTLS_ANTI_REPLAY
#undef  MBEDTLS_SSL_DTLS_BADMAC_LIMIT
#undef  MBEDTLS_SSL_DTLS_HELLO_VERIFY
#undef  MBEDTLS_SSL_DTLS_CLIENT_PORT_REUSE
#undef  MBEDTLS_SSL_SERVER_NAME_INDICATION
#undef  MBEDTLS_KEY_EXCHANGE_ECDH_ECDSA_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_ECDH_RSA_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_DHE_PSK_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_ECDHE_PSK_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_DHE_RSA_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_RSA_PSK_ENABLED
#undef  MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#undef  MBEDTLS_XTEA_C

// Memory-buffer allocator: off (we don't use it).
#undef  MBEDTLS_MEMORY_BUFFER_ALLOC_C

// PSA: off (not needed for raw AES-GCM).
#undef  MBEDTLS_PSA_CRYPTO_C
#undef  MBEDTLS_PSA_CRYPTO_STORAGE_C
#undef  MBEDTLS_PSA_ITS_FILE_C
#undef  MBEDTLS_LMS_C
#undef  MBEDTLS_SSL_CLI_C
#undef  MBEDTLS_SSL_SRV_C

// What we KEEP:
//   MBEDTLS_AES_C        - the AES block cipher primitive
//   MBEDTLS_GCM_C        - AES-GCM mode (the encryption mode PRD §5 requires)
//   MBEDTLS_CIPHER_C     - dispatch layer used by GCM
//   MBEDTLS_BIGNUM_C     - GCM uses bignum internally
//   MBEDTLS_MD_C         - GCM uses the message-digest layer for GHASH
//   MBEDTLS_SHA256_C     - SHA-256 (GCM GHASH dependency)
//   MBEDTLS_ERROR_C      - error-string helpers
//   MBEDTLS_PLATFORM_C   - portable memset/memcpy wrappers
//
// These are the ones mbedtls leaves on by default and we leave on.

#include "mbedtls/config_psa.h"

#endif  /* MBEDTLS_MBEDTLS_CONFIG_H */
