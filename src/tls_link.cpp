#include "tls_link.h"
#include <errno.h>
#include <fcntl.h>
#include <mbedtls/sha256.h>
#include <mbedtls/version.h>
#if MBEDTLS_VERSION_MAJOR < 3
#define mbedtls_sha256 mbedtls_sha256_ret
#endif
#include <string.h>
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

TlsLink::TlsLink() {}

bool TlsLink::connect(const char* ip, uint16_t port, int timeoutMs) {
  close();
  sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  if (inet_pton(AF_INET, ip, &a.sin_addr) != 1) return false;
  fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ < 0) return false;
  int fl = fcntl(fd_, F_GETFL, 0);
  fcntl(fd_, F_SETFL, fl | O_NONBLOCK);
  if (::connect(fd_, (sockaddr*)&a, sizeof(a)) != 0) {
    fd_set w;
    FD_ZERO(&w);
    FD_SET(fd_, &w);
    timeval t = {timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    int err = 0;
    socklen_t l = sizeof(err);
    if (errno != EINPROGRESS || select(fd_ + 1, nullptr, &w, nullptr, &t) != 1 ||
        getsockopt(fd_, SOL_SOCKET, SO_ERROR, &err, &l) != 0 || err) { close(); return false; }
  }
  fcntl(fd_, F_SETFL, fl);
  timeval t = {6, 0};
  setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t));
  setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t));
  return true;
}

int TlsLink::rx(void* c, unsigned char* b, size_t n) {
  int r = ::recv(((TlsLink*)c)->fd_, b, n, 0);
  if (r >= 0) return r;
  return errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_TIMEOUT;
}

int TlsLink::tx(void* c, const unsigned char* b, size_t n) {
  int r = ::send(((TlsLink*)c)->fd_, b, n, 0);
  if (r >= 0) return r;
  return errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_TIMEOUT;
}

bool TlsLink::startTls(const uint8_t pin[32]) {
  if (fd_ < 0 || ready_) return false;
  wrongCert_ = false;
  mbedtls_ssl_init(&ssl_);
  mbedtls_ssl_config_init(&conf_);
  mbedtls_ctr_drbg_init(&rng_);
  mbedtls_entropy_init(&entropy_);
  ready_ = true;                                     // from here close() has something to free
  bool ok = mbedtls_ctr_drbg_seed(&rng_, mbedtls_entropy_func, &entropy_, nullptr, 0) == 0 &&
            mbedtls_ssl_config_defaults(&conf_, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) == 0;
  if (ok) {
    mbedtls_ssl_conf_authmode(&conf_, MBEDTLS_SSL_VERIFY_NONE);   // private CA: compared with the pin below
    mbedtls_ssl_conf_rng(&conf_, mbedtls_ctr_drbg_random, &rng_);
    ok = mbedtls_ssl_setup(&ssl_, &conf_) == 0;
  }
  if (ok) {
    mbedtls_ssl_set_bio(&ssl_, this, tx, rx, nullptr);
    int r;
    while ((r = mbedtls_ssl_handshake(&ssl_)) == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {}
    ok = r == 0;
  }
  if (ok) {
    const mbedtls_x509_crt* c = mbedtls_ssl_get_peer_cert(&ssl_);
    uint8_t h[32];
    ok = c && mbedtls_sha256(c->raw.p, c->raw.len, h, 0) == 0;
    if (ok && memcmp(h, pin, 32)) { wrongCert_ = true; ok = false; }
  }
  if (!ok) close();
  return ok;
}

int TlsLink::read(void* b, size_t n) {
  if (!ready_) return -1;
  int r;
  while ((r = mbedtls_ssl_read(&ssl_, (unsigned char*)b, n)) == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {}
  return r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ? 0 : r;
}

bool TlsLink::write(const void* b, size_t n) {
  const unsigned char* p = (const unsigned char*)b;
  while (ready_ && n) {
    int r = mbedtls_ssl_write(&ssl_, p, n);
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
    if (r <= 0) return false;
    p += r;
    n -= r;
  }
  return n == 0;
}

void TlsLink::close() {
  if (ready_) {
    mbedtls_ssl_free(&ssl_);
    mbedtls_ssl_config_free(&conf_);
    mbedtls_ctr_drbg_free(&rng_);
    mbedtls_entropy_free(&entropy_);
    ready_ = false;
  }
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
}
