// A small TLS client on mbedTLS. Unlike WiFiClientSecure it can open the connection first and
// start TLS later, which FTP data connections need. Also builds on a PC for testing.
#pragma once
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <stddef.h>
#include <stdint.h>

class TlsLink {
 public:
  TlsLink();
  ~TlsLink() { close(); }
  bool connect(const char* ip, uint16_t port, int timeoutMs);
  bool startTls(const uint8_t pin[32]);              // false also if the certificate is not the pinned one
  bool wrongCert() const { return wrongCert_; }
  int read(void* b, size_t n);                       // 0 = closed, < 0 = error or 6 s without data
  bool write(const void* b, size_t n);
  void close();

 private:
  static int rx(void* c, unsigned char* b, size_t n);
  static int tx(void* c, const unsigned char* b, size_t n);
  int fd_ = -1;
  bool ready_ = false, wrongCert_ = false;
  mbedtls_ssl_context ssl_;
  mbedtls_ssl_config conf_;
  mbedtls_ctr_drbg_context rng_;
  mbedtls_entropy_context entropy_;
};
