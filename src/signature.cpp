// Checks the signature of an update: ECDSA on the P-256 curve over the SHA-256 of everything before the last 80 bytes.
#include <mbedtls/ecdsa.h>
#include <mbedtls/ecp.h>
#include "signature.h"
#include "update_keys.h"
#ifndef HUB_SIGNED_UPDATES
#define HUB_SIGNED_UPDATES 1
#endif

bool signedOnly() { return HUB_SIGNED_UPDATES && UPDATE_KEYS > 0; }

bool signatureGood(const uint8_t hash[32], const uint8_t sig[64]) {
  bool good = false;
  mbedtls_ecp_group g;
  mbedtls_mpi r, s;
  mbedtls_ecp_group_init(&g);
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  if (!mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256R1) && !mbedtls_mpi_read_binary(&r, sig, 32) && !mbedtls_mpi_read_binary(&s, sig + 32, 32))
    for (int i = 0; i < UPDATE_KEYS && !good; i++) {   // the everyday key, then the spare
      mbedtls_ecp_point q;
      mbedtls_ecp_point_init(&q);
      good = !mbedtls_ecp_point_read_binary(&g, &q, UPDATE_KEY[i], 65) && !mbedtls_ecp_check_pubkey(&g, &q) && !mbedtls_ecdsa_verify(&g, hash, 32, &q, &r, &s);
      mbedtls_ecp_point_free(&q);
    }
  mbedtls_mpi_free(&s);
  mbedtls_mpi_free(&r);
  mbedtls_ecp_group_free(&g);
  return good;
}
