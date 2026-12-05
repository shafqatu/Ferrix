-----BEGIN PGP SIGNED MESSAGE-----
Hash: SHA512

Format: 3.0 (quilt)
Source: whisper.cpp
Binary: whisper.cpp, whisper.cpp-tools, libwhisper-dev, libwhisper1
Architecture: any all
Version: 1.9.5+dfsg-1
Maintainer: Debian Deep Learning Team <debian-ai@lists.debian.org>
Uploaders: Petter Reinholdtsen <pere@debian.org>, Christian Kastner <ckk@debian.org>, Mathieu Baudier <mbaudier@argeo.org>,
Homepage: https://github.com/ggml-org/whisper.cpp/
Standards-Version: 4.7.4
Vcs-Browser: https://salsa.debian.org/deeplearning-team/whisper.cpp
Vcs-Git: https://salsa.debian.org/deeplearning-team/whisper.cpp.git
Testsuite: autopkgtest
Build-Depends: cmake, debhelper-compat (= 13), libsdl2-dev, libggml-dev (>= 0.10.0), libllama-dev (>= 1:0.6.0), ffmpeg, libavcodec-dev, libavformat-dev, libavutil-dev, libswresample-dev
Package-List:
 libwhisper-dev deb libdevel optional arch=any
 libwhisper1 deb libs optional arch=any
 whisper.cpp deb libs optional arch=all
 whisper.cpp-tools deb libs optional arch=any
Checksums-Sha1:
 32460290d6ceb46d05c9a3c120bb1c4c318dd627 1563332 whisper.cpp_1.9.5+dfsg.orig.tar.xz
 cff0731dde9c352c82d4079ad6c57902316af4d1 7083004 whisper.cpp_1.9.5+dfsg-1.debian.tar.xz
Checksums-Sha256:
 759eff8eae8d3c650a133c2328b87605ba0b9ef2c1201228340a9cc0a1927020 1563332 whisper.cpp_1.9.5+dfsg.orig.tar.xz
 d1c8ee74552f2e17b9c30fb5be0bea7c694093ee9979c24c992b4f48320da898 7083004 whisper.cpp_1.9.5+dfsg-1.debian.tar.xz
Files:
 e418574af68dd8e4f255f3bbeb9dc40c 1563332 whisper.cpp_1.9.5+dfsg.orig.tar.xz
 aaf5f44ed251a235237b783b4d6125cc 7083004 whisper.cpp_1.9.5+dfsg-1.debian.tar.xz

-----BEGIN PGP SIGNATURE-----

iQIzBAEBCgAdFiEEQZ9+mkfDq5UZ8bCjOZU6N95Os2sFAmrJSk0ACgkQOZU6N95O
s2vArg//d/9SCuBDiLlrgSM+HkBCwWlgMs/+gMaOtYNXETfqhTgjIj33a1H9+sJn
9t9tJ4AOMYXnpCSHOcI3P8OefKbuw/AmzI0E4Hsrp6I3JePeXgS3eDIWGqGlv0ku
Zb2ogi7VDQe7Hc7IMbfnZVbfiqWmASj2XCJ4Cl1OViCgWwlJvXIeM/lGLVy8aPgY
1ClGg5Mok76ZZa+/h2Ms1iHUmDBzow24O0VHqISBMjjpkP0l4f9MtouLC9wG0v6U
uvmciKWbfHlLiMmNK5f/cSZUjJj8pHpm7XZt2FFR+LtHgIfGbKB2ZxkGuUAkQOP4
mF/BSWQ18AmLAKAukkJdM0QizOOtW9CpBx33vkwoTiWQt42SAiDU4OFBv07Ng1BT
ZCYrw5KoLjnsSxH0i43ZsHtvpTGP3eoUQY7iEytZgbn+XFE49LQyrs2BKMaLwFFX
hhgxieHSguhJhvgVD4qBO6tTkPsRxlV1gmWY1IqNRzpA5cP7pgnx2bPhk0scDgoz
CupCo4BvFDv8P98cLU7Zag6UXhxtZc6VSlPkPMalKzQyyW187kxbSIe/lgaZ3Cnw
mP+gfvXxPHx0P9KZQDgOxbe/3bkTkrycrkgScdiHIO+sTwtvhODpI4KwoQhM4v4F
OHgRWk+nlI9Q7YYxROA7Bq65dyx33cRDK8SNPocsZDYuO1wi7TE=
=8XtD
-----END PGP SIGNATURE-----
