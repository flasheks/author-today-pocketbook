// Over-the-air updates from GitHub releases (no network/UI here: pure logic, so the
// host tests can cover the manifest, version comparison and the signature check).
//
// Release assets (in the GitHub release marked "latest"):
//   latest.json          - manifest: version / url / sig / sha256 / size / notes
//   author.today.app     - the ARM binary
//   author.today.app.sig - RSA-SHA256 signature of the binary
//
// The manifest's URLs are relative to the manifest itself ("author.today.app"), so the
// stable "releases/latest/download/" URLs work without hard-coding a tag.
#pragma once

#include <string>

struct UpdateInfo {
    std::string version;
    std::string url;      // relative to the manifest URL (or absolute)
    std::string sigUrl;   // relative to the manifest URL (or absolute)
    std::string sha256;   // lowercase hex of the binary
    long long size = 0;
    std::string notes;
};

namespace update {

// Stable URL of the manifest: the "latest" release of the repository.
const char *manifestUrl();

// Parses latest.json. Fails when version/url/sha256 are missing.
bool parseManifest(const std::string &json, UpdateInfo &info, std::string &err);

// "1.10" is newer than "1.9"; only a strictly newer remote version returns true.
bool versionNewer(const std::string &remote, const std::string &current);

// Resolves `ref` against `base` (the manifest URL) when it is relative.
std::string resolveUrl(const std::string &base, const std::string &ref);

// SHA-256 of a buffer as lowercase hex.
std::string sha256Hex(const std::string &data);

// RSA-SHA256 (PKCS#1 v1.5) check of `data` with a PEM public key. Empty key = false.
bool verifySignature(const std::string &data, const std::string &signature,
                     const std::string &publicKeyPem);

// Sanity check for a downloaded app: ELF executable for 32-bit ARM, plausible size.
bool looksLikeArmApp(const std::string &data);

}  // namespace update
