#include "falcon/platform/tls_http.hpp"

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstdlib>
#include <mutex>

namespace falcon {

namespace {

std::string sslProblem() {
    const unsigned long code = ERR_get_error();
    if (code == 0) return "the connection failed";
    char text[256];
    ERR_error_string_n(code, text, sizeof text);
    return text;
}

// One context for all connections: the settings, and the certificates read once.
SSL_CTX* sharedContext() {
    static SSL_CTX* context = [] {
        SSL_CTX* made = SSL_CTX_new(TLS_client_method());
        if (made == nullptr) return made;
        SSL_CTX_set_min_proto_version(made, TLS1_2_VERSION);
        SSL_CTX_set_verify(made, SSL_VERIFY_PEER, nullptr);
        SSL_CTX_set_mode(made, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_AUTO_RETRY);
#ifdef SSL_OP_IGNORE_UNEXPECTED_EOF
        SSL_CTX_set_options(made, SSL_OP_IGNORE_UNEXPECTED_EOF);  // (a server that closes the connection without the TLS goodbye has ended its answer; lengths are checked by the HTTP layer)
#endif
        // SSL_CERT_FILE / SSL_CERT_DIR, and the place this OpenSSL was built to look in...
        SSL_CTX_set_default_verify_paths(made);
        // ...and the places the distributions put their bundle, which an OpenSSL linked into the program does not know about.
        for (const char* bundle : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/pki/tls/cacert.pem", "/etc/ssl/cert.pem"}) {
            if (access(bundle, R_OK) == 0 && SSL_CTX_load_verify_locations(made, bundle, nullptr) == 1) break;
        }
#ifdef __ANDROID__
        // The app carries its own bundle and names it in SSL_CERT_FILE, and the phone's own roots are read too: a phone was served a chain the bundle
        // alone did not accept, although its web view did. (One file each, named by a hash OpenSSL no longer uses, so they are loaded one by one.)
        if (const char* bundle = std::getenv("SSL_CERT_FILE")) SSL_CTX_load_verify_locations(made, bundle, nullptr);
        for (const std::string directory : {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts"}) {  // Android 14 on, before it
            DIR* listing = opendir(directory.c_str());
            if (listing == nullptr) continue;
            while (const dirent* entry = readdir(listing)) {
                if (entry->d_name[0] != '.') SSL_CTX_load_verify_locations(made, (directory + "/" + entry->d_name).c_str(), nullptr);
            }
            closedir(listing);
            break;
        }
        ERR_clear_error();  // (a root both lists hold is reported as an error)
#endif
        return made;
    }();
    return context;
}

// A TCP connection to host:port, or -1 (with `error`).
int connectSocket(const std::string& host, int port, int connectTimeoutMs, std::string& error) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || found == nullptr) {
        error = "no internet connection (could not find " + host + ")";
        return -1;
    }
    int descriptor = -1;
    for (addrinfo* a = found; a != nullptr && descriptor < 0; a = a->ai_next) {
        int type = a->ai_socktype;
#ifdef SOCK_CLOEXEC
        type |= SOCK_CLOEXEC;  // (macOS has none: the flag is set on the descriptor below instead)
#endif
        const int candidate = ::socket(a->ai_family, type, a->ai_protocol);
        if (candidate < 0) continue;
#ifndef SOCK_CLOEXEC
        fcntl(candidate, F_SETFD, fcntl(candidate, F_GETFD, 0) | FD_CLOEXEC);
#endif
        const int flags = fcntl(candidate, F_GETFL, 0);
        fcntl(candidate, F_SETFL, flags | O_NONBLOCK);  // (to be able to stop waiting for an address that does not answer)
        int result = ::connect(candidate, a->ai_addr, a->ai_addrlen);
        if (result != 0 && errno == EINPROGRESS) {
            pollfd waiting{candidate, POLLOUT, 0};
            int problem = 0;
            socklen_t size = sizeof problem;
            result = poll(&waiting, 1, connectTimeoutMs) == 1 && getsockopt(candidate, SOL_SOCKET, SO_ERROR, &problem, &size) == 0 && problem == 0 ? 0 : -1;
        }
        if (result == 0) {
            fcntl(candidate, F_SETFL, flags);
            descriptor = candidate;
        } else {
            ::close(candidate);
        }
    }
    freeaddrinfo(found);
    if (descriptor < 0) error = "could not connect to " + host;
    return descriptor;
}

}  // namespace

struct TlsStream::Impl {
    int descriptor = -1;
    SSL* ssl = nullptr;
};

TlsStream::TlsStream() : impl_(std::make_unique<Impl>()) {}

TlsStream::~TlsStream() { close(); }

bool TlsStream::isOpen() const { return impl_->ssl != nullptr; }

void TlsStream::close() {
    if (impl_->ssl != nullptr) {
        SSL_shutdown(impl_->ssl);
        SSL_free(impl_->ssl);
        impl_->ssl = nullptr;
    }
    if (impl_->descriptor >= 0) {
        ::close(impl_->descriptor);
        impl_->descriptor = -1;
    }
    buffered_.clear();
    bufferedAt_ = 0;
}

bool TlsStream::connect(const std::string& host, int port, int connectTimeoutMs, int ioTimeoutMs, std::string& error) {
    close();
    static std::once_flag once;
    std::call_once(once, [] { std::signal(SIGPIPE, SIG_IGN); });  // (a server that hangs up must not end the whole program from inside a write)

    impl_->descriptor = connectSocket(host, port, connectTimeoutMs, error);
    if (impl_->descriptor < 0) return false;
    const int one = 1;
    setsockopt(impl_->descriptor, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    timeval limit{ioTimeoutMs / 1000, (ioTimeoutMs % 1000) * 1000};
    setsockopt(impl_->descriptor, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(impl_->descriptor, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);

    SSL_CTX* context = sharedContext();
    impl_->ssl = context != nullptr ? SSL_new(context) : nullptr;
    if (impl_->ssl == nullptr || SSL_set_fd(impl_->ssl, impl_->descriptor) != 1 || SSL_set_tlsext_host_name(impl_->ssl, host.c_str()) != 1 || SSL_set1_host(impl_->ssl, host.c_str()) != 1) {
        error = "the secure connection cannot start";
        close();
        return false;
    }
    if (SSL_connect(impl_->ssl) != 1) {
        const long verify = SSL_get_verify_result(impl_->ssl);
#ifdef __ANDROID__
        // (how many roots were read says whether the bundle or the server is at fault)
        const std::string hint = "check the phone's date and time; " + std::to_string(sk_X509_OBJECT_num(X509_STORE_get0_objects(SSL_CTX_get_cert_store(context)))) + " root certificates loaded";
#else
        const std::string hint = "check the PC's date and time";
#endif
        error = verify != X509_V_OK ? "the certificate of " + host + " is not accepted (" + X509_verify_cert_error_string(verify) + "; " + hint + ")"
                                    : "the secure connection to " + host + " failed (" + sslProblem() + ")";
        close();
        return false;
    }
    return true;
}

bool TlsStream::writeAll(const char* data, std::size_t size) {
    if (impl_->ssl == nullptr) return false;
    std::size_t sent = 0;
    while (sent < size) {
        const int written = SSL_write(impl_->ssl, data + sent, static_cast<int>(std::min<std::size_t>(size - sent, 1u << 20)));
        if (written <= 0) return false;
        sent += static_cast<std::size_t>(written);
    }
    return true;
}

int TlsStream::receive(char* buffer, std::size_t size) {
    if (impl_->ssl == nullptr) return -1;
    const int got = SSL_read(impl_->ssl, buffer, static_cast<int>(std::min<std::size_t>(size, 1u << 20)));
    if (got > 0) return got;
    const int why = SSL_get_error(impl_->ssl, got);
    return why == SSL_ERROR_ZERO_RETURN ? 0 : (why == SSL_ERROR_SYSCALL && got == 0 ? 0 : -1);  // (a server that just closes without the TLS goodbye is an end too)
}

}  // namespace falcon
