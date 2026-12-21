#!/usr/bin/env python3
"""Use the precomputed signature fixture in the update tests instead of signing in C++."""
import io

TEST_CPP = "/mnt/d/ProgLang/pocketbook/tests/test_offline.cpp"
TEST_SH = "/mnt/d/ProgLang/pocketbook/scripts/test_offline.sh"

cpp = io.open(TEST_CPP, encoding="utf-8").read()
start = cpp.find("        // Signature check with a test RSA key")
end = cpp.find("        check(!update::looksLikeArmApp(", start)
if start < 0 or end < 0:
    raise SystemExit("signature test block not found")

new_block = '''        // Signature check with the test RSA key (fixtures signed with openssl dgst).
        const char *pubPath = getenv("AT_TEST_PUBKEY");
        const char *sigPath = getenv("AT_TEST_SIG");
        const char *payloadPath = getenv("AT_TEST_PAYLOAD");
        std::string publicPem;
        std::string signature;
        std::string payload;
        bool fixturesLoaded = pubPath && sigPath && payloadPath &&
                              util::readFile(pubPath, publicPem) &&
                              util::readFile(sigPath, signature) &&
                              util::readFile(payloadPath, payload);
        if (fixturesLoaded) {
            // readFile is binary-safe; strip a trailing newline if an editor added one
            while (!payload.empty() && payload[payload.size() - 1] == '\\n') {
                payload.erase(payload.size() - 1);
            }
        }
        check(fixturesLoaded, "signature fixtures loaded");
        if (fixturesLoaded) {
            check(update::verifySignature(payload, signature, publicPem),
                  "valid signature accepted");
            check(!update::verifySignature(payload + "!", signature, publicPem),
                  "tampered payload rejected");
            check(!update::verifySignature(payload, signature, ""),
                  "missing key rejected");
            check(!update::verifySignature(payload, "garbage", publicPem),
                  "garbage signature rejected");
        }

'''
cpp = cpp[:start] + new_block + cpp[end:]
io.open(TEST_CPP, "w", encoding="utf-8").write(cpp)
print("signature test block replaced")

sh = io.open(TEST_SH, encoding="utf-8").read()
if "AT_TEST_SIG" not in sh:
    idx = sh.rfind('"$OUT"')
    sh = sh[:idx] + 'export AT_TEST_SIG="$ROOT/tests/fixtures/update-payload.sig"\n' \
         'export AT_TEST_PAYLOAD="$ROOT/tests/fixtures/update-payload.txt"\n' \
         'export AT_TEST_APP="$ROOT/build/author.today.lab.app"\n' + sh[idx:]
    io.open(TEST_SH, "w", encoding="utf-8").write(sh)
    print("script fixtures exported")
