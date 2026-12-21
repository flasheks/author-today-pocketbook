// TEST public key (tests/fixtures/test-release-private.pem signs the fake update).
// The smoke_update build embeds this instead of app/src/release_key.h.
#pragma once

namespace update {
static const char *const kReleasePublicKeyPem =
    "-----BEGIN PUBLIC KEY-----\nMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAx52+x5dbIibQexLfW5Bj\nxL0nUlH+FAek37uzS45CzusO9+XGzancHEgdBOKL6d1m37427JqEF5CINGfGtsLc\nWC7I3qYLccpZuu0WW1yvNH9/aC1Bm3GS6TDF0K0ADiMwA8m0d9sX8qlkWD7lr+6y\nPVxWTJomBWIdF4aKhUorgrPTMNB/MSNFSJdqQEy1ZTGaHddv/q6Tb5hFBnr6HtLD\nl3Gg+uad+4FO2dezPAFu9L4pX2ryjb1nJ3Az2o4ww4pQfRGj/s4ScNSo4+W/vX3d\nhRoP5qqRJUBc9s7SjtTpvCpb7PHLSolWnlfezMq7SNDHeWW9npKmw99dDGEZwq/M\nfwIDAQAB\n-----END PUBLIC KEY-----\n";
}  // namespace update
