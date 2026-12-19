#include "Platform.h"
#include <new>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef ARDUINO_ARCH_ESP32
#include <Arduino.h>
// The Arduino 2.x WiFi library shadows the IDF header of the same name.
extern "C" esp_err_t esp_crt_bundle_attach(void *);
#else
#include <chrono>
#include <arpa/inet.h>
#endif
#include <netdb.h>
#include <sys/socket.h>
#include <sys/poll.h>
#if defined(ARDUINO_ARCH_ESP32) || defined(NOSTR_TEST_MBEDTLS)
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/version.h>
#else
#include <openssl/ssl.h>
#include <openssl/err.h>
#endif

namespace Nostr {
namespace detail {
class TimedTransport : public Transport {
  public:
    uint32_t millis() override {
#ifdef ARDUINO_ARCH_ESP32
        return ::millis();
#else
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
#endif
    }
    uint64_t unixTime() override { return time(nullptr); }
};

static int dial(const Endpoint &e) {
    addrinfo hints = {}, *addr = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char port[8];
    snprintf(port, sizeof port, "%u", e.port);
    if (getaddrinfo(e.host, port, &hints, &addr))
        return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
#ifdef SO_NOSIGPIPE
    int yes = 1;
    if (fd >= 0)
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
    bool ok = fd >= 0 && fcntl(fd, F_SETFL, O_NONBLOCK) == 0 &&
              (::connect(fd, addr->ai_addr, addr->ai_addrlen) == 0 || errno == EINPROGRESS);
    freeaddrinfo(addr);
    if (!ok && fd >= 0)
        ::close(fd);
    return ok ? fd : -1;
}

#if defined(ARDUINO_ARCH_ESP32) || defined(NOSTR_TEST_MBEDTLS)
// The client uses one immutable trust configuration across its relay slots.
// Never share a live TLS session or resume a session on a replacement relay.
struct Trust {
    mbedtls_ssl_config config;
    mbedtls_x509_crt roots;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    Trust() {
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&roots);
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&rng);
    }
    ~Trust() {
        mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&roots);
        mbedtls_ctr_drbg_free(&rng);
        mbedtls_entropy_free(&entropy);
    }
    bool setup(const char *pem) {
        if (mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, nullptr, 0) ||
            mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT))
            return false;
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
#if MBEDTLS_VERSION_NUMBER >= 0x03020000
        mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
#else
        mbedtls_ssl_conf_min_version(&config, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
#endif
#ifdef ARDUINO_ARCH_ESP32
        if (!pem)
            return esp_crt_bundle_attach(&config) == ESP_OK;
#endif
        if (!pem ||
            mbedtls_x509_crt_parse(&roots, reinterpret_cast<const uint8_t *>(pem), strlen(pem) + 1))
            return false;
        mbedtls_ssl_conf_ca_chain(&config, &roots, nullptr);
        return true;
    }
};

#ifndef MBEDTLS_HAVE_TIME_DATE
// The tested Arduino core omits Mbed TLS's built-in date check.
static uint64_t stamp(const mbedtls_x509_time &date) {
    return ((((uint64_t(date.year) * 100 + date.mon) * 100 + date.day) * 100 + date.hour) * 100 +
            date.min) *
               100 +
           date.sec;
}
static bool currentChain(const mbedtls_ssl_context &ssl) {
    time_t now = time(nullptr);
    struct tm utc;
    if (!gmtime_r(&now, &utc))
        return false;
    mbedtls_x509_time date = {utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                              utc.tm_hour,        utc.tm_min,     utc.tm_sec};
    const uint64_t at = stamp(date);
    const auto *cert = mbedtls_ssl_get_peer_cert(&ssl);
    if (!cert)
        return false;
    for (; cert; cert = cert->next)
        if (at < stamp(cert->valid_from) || at > stamp(cert->valid_to))
            return false;
    return true;
}
#endif

struct Channel {
    mbedtls_ssl_context ssl;
    mbedtls_net_context socket;
    bool ready = false, connecting = false;
    Channel() {
        mbedtls_ssl_init(&ssl);
        mbedtls_net_init(&socket);
    }
    ~Channel() {
        mbedtls_net_free(&socket);
        mbedtls_ssl_free(&ssl);
    }
    void release() {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_init(&ssl);
        ready = false;
    }
    void close() {
        mbedtls_net_free(&socket);
        connecting = false;
        // Reset wipes the session and keeps the two large record buffers in
        // place. A failed reset must discard the context before another dial.
        if (ready && mbedtls_ssl_session_reset(&ssl))
            release();
    }
    int start(const Endpoint &e, const Trust &trust) {
        if (!ready) {
            if (mbedtls_ssl_setup(&ssl, &trust.config)) {
                release();
                return -1;
            }
            ready = true;
        }
        if (mbedtls_ssl_set_hostname(&ssl, e.host))
            return -1;
        socket.fd = dial(e);
        if (socket.fd < 0)
            return -1;
        mbedtls_ssl_set_bio(&ssl, &socket, mbedtls_net_send, mbedtls_net_recv, nullptr);
        connecting = true;
        return 0;
    }
    int handshake() {
        if (connecting) {
            pollfd p = {socket.fd, POLLOUT, 0};
            int rc = ::poll(&p, 1, 0);
            if (!rc || (rc < 0 && errno == EINTR))
                return 0;
            int err = 0;
            socklen_t size = sizeof err;
            if (rc < 0 || !(p.revents & POLLOUT) ||
                getsockopt(socket.fd, SOL_SOCKET, SO_ERROR, &err, &size) || err)
                return -1;
            connecting = false;
        }
        int rc = mbedtls_ssl_handshake(&ssl);
        if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE)
            return 0;
        if (rc || mbedtls_ssl_get_verify_result(&ssl))
            return -1;
#ifndef MBEDTLS_HAVE_TIME_DATE
        if (!currentChain(ssl))
            return -1;
#endif
        return 1;
    }
};

class Device final : public TimedTransport {
    Trust *trust = nullptr;
    Channel channels[3];
    static int result(int n) {
        if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE)
            return 0;
        return n > 0 ? n : -1;
    }

  public:
    ~Device() override {
        for (auto &c : channels)
            c.release();
        delete trust;
    }
    int connect(unsigned i, const Endpoint &e, const char *pem) override {
        if (!trust) {
            trust = new (std::nothrow) Trust;
            if (!trust || !trust->setup(pem)) {
                delete trust;
                trust = nullptr;
                return -1;
            }
        }
        Channel &c = channels[i];
        return c.socket.fd < 0 ? c.start(e, *trust) : c.handshake();
    }
    int read(unsigned i, uint8_t *buf, size_t n) override {
        return result(mbedtls_ssl_read(&channels[i].ssl, buf, n));
    }
    int write(unsigned i, const uint8_t *buf, size_t n) override {
        return result(mbedtls_ssl_write(&channels[i].ssl, buf, n));
    }
    void close(unsigned i) override { channels[i].close(); }
    void release(unsigned i) override { channels[i].release(); }
};
#else
class Device final : public TimedTransport {
    SSL *tls[3] = {};
    int sockets[3] = {-1, -1, -1};
    static int result(SSL *s, int n) {
        if (n > 0)
            return n;
        int err = SSL_get_error(s, n);
        return err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE ? 0 : -1;
    }
    static SSL *session(int fd, const char *host, const char *pem) {
        SSL_CTX *c = SSL_CTX_new(TLS_client_method());
        if (!c)
            return nullptr;
        SSL_CTX_set_verify(c, SSL_VERIFY_PEER, nullptr);
        bool trusted = false;
        if (pem) {
            BIO *io = BIO_new_mem_buf(pem, -1);
            X509 *cert = io ? PEM_read_bio_X509(io, nullptr, nullptr, nullptr) : nullptr;
            trusted = cert && X509_STORE_add_cert(SSL_CTX_get_cert_store(c), cert);
            X509_free(cert);
            BIO_free(io);
        } else
            trusted = SSL_CTX_set_default_verify_paths(c);
        SSL *s = trusted ? SSL_new(c) : nullptr;
        SSL_CTX_free(c);
        unsigned char addr[4];
        if (s && SSL_set_fd(s, fd) && SSL_set_tlsext_host_name(s, host) &&
            (inet_pton(AF_INET, host, addr) == 1
                 ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(s), host)
                 : SSL_set1_host(s, host)))
            return s;
        SSL_free(s);
        return nullptr;
    }

  public:
    int connect(unsigned i, const Endpoint &e, const char *pem) override {
        if (!tls[i]) {
            int fd = sockets[i] = dial(e);
            if (fd < 0 || !(tls[i] = session(fd, e.host, pem)))
                return -1;
        }
        ERR_clear_error();
        return result(tls[i], SSL_connect(tls[i]));
    }
    int read(unsigned i, uint8_t *buf, size_t n) override {
        ERR_clear_error();
        return result(tls[i], SSL_read(tls[i], buf, n));
    }
    int write(unsigned i, const uint8_t *buf, size_t n) override {
        ERR_clear_error();
        return result(tls[i], SSL_write(tls[i], buf, n));
    }
    void close(unsigned i) override {
        SSL_free(tls[i]);
        tls[i] = nullptr;
        if (sockets[i] != -1)
            ::close(sockets[i]);
        sockets[i] = -1;
    }
};
#endif
Transport *platform() { return new (std::nothrow) Device; }
} // namespace detail
} // namespace Nostr
