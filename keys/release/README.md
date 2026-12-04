# Ferrix release keys: the public parts

Exported by `scripts/release-keys.sh export` from the key image on 2026-12-04T19:14Z.
The private parts are only in the encrypted key image and its USB copy (keys/README.md).
What each key signs: docs/design.md, "Release builds, keys and publishing".

| File | What it is | SHA-256 fingerprint |
|---|---|---|
| ferrix-secureboot.crt, ferrix-mok.der | Secure Boot / MOK certificate (RSA 2048, SHA-256), `CN=Ferrix release Secure Boot key,O=Ferrix`, valid Dec  4 19:14:36 2026 GMT to Dec  3 19:14:36 2056 GMT | `08d78403ec00868dd9e25e15764dbfd43515618b55062d4390fb5bb2c44f08ce` |
| tpm2-pcr-public-key.pem | the security chip's initrd PCR key (RSA 2048) | `6f7df49a1916b6f020451b0a7fd87220645b6fac96cdd212b450ce206c1acf3d` |
| import-pubring.gpg | the update key (GnuPG, ed25519, no expiry): Ferrix release update signing key | `87D313FFFF0465EB4F2FBCC1C232FF57BC32783E` (GnuPG fingerprint) |
| ferrix-mldsa.pem | the post-quantum signing key (ML-DSA-65) | `33403e76bbf4a84b6e7dcded840812adb6dccd676efa620db52144e114791f86` |

To check a copy of the key image against these: `scripts/release-keys.sh status` with it mounted.
