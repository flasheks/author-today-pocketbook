#!/usr/bin/env python3
"""Generate tests/fixtures/test-release-key.h from the test public key."""
import io

pem = io.open("/mnt/d/ProgLang/pocketbook/tests/fixtures/test-release-public.pem",
              encoding="utf-8").read()
lines = [line for line in pem.splitlines() if line.strip()]
escaped = "\\n".join(lines)
header = (
    "// TEST public key (tests/fixtures/test-release-private.pem signs the fake update).\n"
    "// The smoke_update build embeds this instead of app/src/release_key.h.\n"
    "#pragma once\n\n"
    "namespace update {\n"
    "static const char *const kReleasePublicKeyPem =\n"
    '    "%s\\n";\n'
    "}  // namespace update\n" % escaped
)
io.open("/mnt/d/ProgLang/pocketbook/tests/fixtures/test-release-key.h", "w",
        encoding="utf-8").write(header)
print("test-release-key.h written")
