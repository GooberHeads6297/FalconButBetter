// Run on an emulator by CI (.github/workflows/android.yml): asks each server signing in needs for its front page, with the launcher's own HTTPS. Any answer
// will do, it is the certificate that is being checked. It also says whether OpenSSL finds SSL_CERT_FILE by itself.
#include "http.hpp"

#include <openssl/ssl.h>

#include <cstdio>

int main() {
    SSL_CTX* plain = SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_default_verify_paths(plain);
    std::printf("default paths alone: %d root certificates\n", sk_X509_OBJECT_num(X509_STORE_get0_objects(SSL_CTX_get_cert_store(plain))));
    SSL_CTX_free(plain);

    const auto http = launcher::makeSocketHttpClient("FalconLauncher (check)");
    bool all = true;
    for (const char* host : {"login.live.com", "user.auth.xboxlive.com", "xsts.auth.xboxlive.com", "api.minecraftservices.com", "piston-meta.mojang.com", "github.com"}) {
        const launcher::HttpResponse answer = http->get(std::string("https://") + host + "/");
        std::printf("%s: %d %s\n", host, static_cast<int>(answer.status), answer.status > 0 ? "" : answer.error.c_str());
        all = all && answer.status > 0;
    }
    std::printf("%s\n", all ? "all reached" : "not all reached");
    return all ? 0 : 1;
}
