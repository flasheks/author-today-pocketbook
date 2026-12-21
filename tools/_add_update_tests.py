#!/usr/bin/env python3
"""Add the update-module tests to the offline test suite."""
import io

TEST_CPP = "/mnt/d/ProgLang/pocketbook/tests/test_offline.cpp"
TEST_SH = "/mnt/d/ProgLang/pocketbook/scripts/test_offline.sh"

cpp = io.open(TEST_CPP, encoding="utf-8").read()
if '#include "../app/src/update.h"' not in cpp:
    cpp = cpp.replace('#include "../app/src/fb2.h"',
                      '#include "../app/src/fb2.h"\n#include "../app/src/update.h"')

if "verifySignature" not in cpp:
    block = r'''
    // ---- OTA update helpers ---------------------------------------------------
    {
        const std::string manifest =
            "{\"version\":\"1.3\",\"url\":\"author.today.app\","
            "\"sig\":\"author.today.app.sig\",\"sha256\":\"AABBCC\","
            "\"size\":1234567,\"notes\":\"Строка 1\\nСтрока 2 \\\"в кавычках\\\"\"}";
        UpdateInfo info;
        std::string updateErr;
        bool parsed = update::parseManifest(manifest, info, updateErr);
        check(parsed, "manifest parsed", updateErr);
        check(info.version == "1.3", "manifest version", info.version);
        check(info.url == "author.today.app", "manifest url", info.url);
        check(info.sigUrl == "author.today.app.sig", "manifest sig url", info.sigUrl);
        check(info.sha256 == "aabbcc", "manifest sha lowercase", info.sha256);
        check(info.size == 1234567, "manifest size", std::to_string(info.size));
        check(info.notes.find("Строка 1\nСтрока 2 \"в кавычках\"") != std::string::npos,
              "manifest notes unescaped", info.notes);
        UpdateInfo broken;
        check(!update::parseManifest("{\"url\":\"x\"}", broken, updateErr),
              "manifest without version rejected");

        check(update::versionNewer("1.2", "1.1"), "1.2 is newer than 1.1");
        check(!update::versionNewer("1.1", "1.2"), "1.1 is not newer than 1.2");
        check(!update::versionNewer("1.2", "1.2"), "same version is not newer");
        check(update::versionNewer("1.10", "1.9"), "1.10 is newer than 1.9");
        check(update::versionNewer("2.0", "1.99"), "2.0 is newer than 1.99");
        check(update::versionNewer("1.2.1", "1.2"), "1.2.1 is newer than 1.2");

        const std::string base =
            "https://github.com/flasheks/author-today-pocketbook/"
            "releases/latest/download/latest.json";
        check(update::resolveUrl(base, "author.today.app") ==
                  "https://github.com/flasheks/author-today-pocketbook/releases/latest/download/"
                  "author.today.app",
              "relative url resolved next to the manifest");
        check(update::resolveUrl(base, "https://example.com/a.app") ==
                  "https://example.com/a.app",
              "absolute url kept");
        check(update::resolveUrl(base, "/raw/x") == "https://github.com/raw/x",
              "root-relative url resolved");

        check(update::sha256Hex("abc") ==
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
              "sha256 of abc", update::sha256Hex("abc"));

        // Signature check with a test RSA key (tests/fixtures/test-release-*.pem).
        const char *privPath = getenv("AT_TEST_PRIVKEY");
        const char *pubPath = getenv("AT_TEST_PUBKEY");
        std::string privatePem;
        std::string publicPem;
        bool keysLoaded = privPath && pubPath && util::readFile(privPath, privatePem) &&
                          util::readFile(pubPath, publicPem);
        check(keysLoaded, "test signing keys loaded");
        if (keysLoaded) {
            const std::string payload = "release payload for signature test";
            BIO *bio = BIO_new_mem_buf(privatePem.data(), (int)privatePem.size());
            EVP_PKEY *key = bio ? PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr) : nullptr;
            if (bio) BIO_free(bio);
            std::string signature;
            if (key) {
                EVP_MD_CTX *ctx = EVP_MD_CTX_create();
                unsigned char sig[512];
                unsigned int sigLen = 0;
                if (ctx && EVP_DigestSignInit(ctx, nullptr, EVP_sha256(), nullptr, key) == 1 &&
                    EVP_DigestSignUpdate(ctx, payload.data(), payload.size()) == 1 &&
                    EVP_DigestSignFinal(ctx, sig, &sigLen) == 1) {
                    signature.assign((const char *)sig, sigLen);
                }
                if (ctx) EVP_MD_CTX_destroy(ctx);
                EVP_PKEY_free(key);
            }
            check(!signature.empty(), "test payload signed");
            check(update::verifySignature(payload, signature, publicPem),
                  "valid signature accepted");
            check(!update::verifySignature(payload + "!", signature, publicPem),
                  "tampered payload rejected");
            check(!update::verifySignature(payload, signature, ""),
                  "missing key rejected");
            check(!update::verifySignature(payload, "garbage", publicPem),
                  "garbage signature rejected");
        }

        check(!update::looksLikeArmApp("not an executable"),
              "text is not an ARM app");
        const char *appPath = getenv("AT_TEST_APP");
        std::string appBytes;
        if (appPath && util::readFile(appPath, appBytes)) {
            check(update::looksLikeArmApp(appBytes), "built app looks like an ARM ELF");
        }
    }

'''
    anchor = '    printf("\\n%s (%d failure(s))\\n", failures == 0 ? "ALL OFFLINE TESTS PASSED" : "OFFLINE TESTS FAILED",'
    if anchor not in cpp:
        raise SystemExit("test anchor not found")
    cpp = cpp.replace(anchor, block + anchor)
    io.open(TEST_CPP, "w", encoding="utf-8").write(cpp)
    print("update tests added")

sh = io.open(TEST_SH, encoding="utf-8").read()
if "update.cpp" not in sh:
    sh = sh.replace('"$ROOT/app/src/fb2.cpp" \\', '"$ROOT/app/src/fb2.cpp" "$ROOT/app/src/update.cpp" \\')
    sh = sh.replace('-o "$OUT" -l:libcurl.so.4 -lz', '-o "$OUT" -l:libcurl.so.4 -lz -lcrypto')
    io.open(TEST_SH, "w", encoding="utf-8").write(sh)
    print("offline test script updated")

if "openssl/evp.h" not in cpp:
    cpp = io.open(TEST_CPP, encoding="utf-8").read()
    cpp = cpp.replace('#include <string>', '#include <string>\n\n#include <openssl/evp.h>\n#include <openssl/pem.h>')
    io.open(TEST_CPP, "w", encoding="utf-8").write(cpp)
    print("openssl includes added")
