// Public half of the release signing key. The private key is kept outside the repository
// (C:\Users\usr\.author-today-release\release-private.pem) and signs each release with
//   openssl dgst -sha256 -sign release-private.pem -out author.today.app.sig author.today.app
// The app verifies that signature before replacing itself.
#pragma once

namespace update {
static const char *const kReleasePublicKeyPem =
    "-----BEGIN PUBLIC KEY-----\nMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAq8F0mHk7ogoQcZurj6MM\n7++gG5+hkKf+3dxHntmyLQtwLnJacHlwa7jPRaJaaVkN4/wt+mtqW+NFx+7SPzXG\nhRuUD7A564/aA3knjVYhLAyvDavEw8awd+Oomsq92g35I0ftmY1ortrrUOpMiisC\nWdntAf8xYjNpuYKT5K3PQRn5ti/B3jFbfYb1fUg1I6fAEHNt7GUQkFkbJeJwnfoD\nYgKf+M4aAafsnGM1E93/zVoIT6eiJ0ygrSSa9cwmR2OqAgOY/zc+CgzqeSajfa/q\n9EvNMABzTYYKjzJkdHpAmvAjkO898kj49pQF+79/A+gSGt6JUM388bK+QQxox9Eg\nQwIDAQAB\n-----END PUBLIC KEY-----\n";
}  // namespace update