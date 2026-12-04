-----BEGIN PGP SIGNED MESSAGE-----
Hash: SHA512

Format: 3.0 (quilt)
Source: llama.cpp
Binary: llama.cpp, libllama1, libllama-dev, llama.cpp-tools, llama.cpp-tools-extra, llama.cpp-tools-conversion, llama.cpp-services, llama.cpp-examples, llama.cpp-tests, python3-gguf
Architecture: any all
Version: 1:1.0.0+dfsg-1
Maintainer: Debian Deep Learning Team <debian-ai@lists.debian.org>
Uploaders: Christian Kastner <ckk@debian.org>, Mathieu Baudier <mbaudier@argeo.org>,
Homepage: https://github.com/ggml-org/llama.cpp/
Standards-Version: 4.7.4
Vcs-Browser: https://salsa.debian.org/deeplearning-team/llama.cpp
Vcs-Git: https://salsa.debian.org/deeplearning-team/llama.cpp.git
Testsuite: autopkgtest
Testsuite-Triggers: ca-certificates, dpkg-dev, libggml1-backend-cuda, libggml1-backend-hip, libggml1-backend-vulkan, mesa-vulkan-drivers, nvidia-vulkan-icd, wget
Build-Depends: dh-sequence-bash-completion, cmake, dh-python, dh-sequence-installsysusers, debhelper-compat (= 13), help2man, libssl-dev, libggml-dev (>= 1.0.0), pkgconf, po-debconf
Build-Depends-Indep: dh-sequence-python3, python3-all, pybuild-plugin-pyproject, python3-poetry-core, python3-numpy, python3-tqdm, python3-yaml, python3-sentencepiece, python3-pytest
Package-List:
 libllama-dev deb libdevel optional arch=any
 libllama1 deb libs optional arch=any
 llama.cpp deb science optional arch=all
 llama.cpp-examples deb science optional arch=any
 llama.cpp-services deb science optional arch=all
 llama.cpp-tests deb science optional arch=any
 llama.cpp-tools deb science optional arch=any
 llama.cpp-tools-conversion deb science optional arch=all
 llama.cpp-tools-extra deb science optional arch=any
 python3-gguf deb python optional arch=all
Checksums-Sha1:
 0fad33efd113292c71ab6a30b927c1245a6c0ff8 8661300 llama.cpp_1.0.0+dfsg.orig.tar.xz
 df3ea6fcfeb85637008806c2e8572e7d8c8339d1 72284 llama.cpp_1.0.0+dfsg-1.debian.tar.xz
Checksums-Sha256:
 100a15f3fc669cbefcceb24c4ea15fc83ff5854976aec9d4fa2837301589a6a1 8661300 llama.cpp_1.0.0+dfsg.orig.tar.xz
 ff52f24e364865ff22d2e0c87a927a8651bac97b3c11f1b19cedf948cd2d8774 72284 llama.cpp_1.0.0+dfsg-1.debian.tar.xz
Files:
 403e6a092accfd1a5cbf72c0ccf76e54 8661300 llama.cpp_1.0.0+dfsg.orig.tar.xz
 306c2eb7c859bee4af6e50f6136ffa57 72284 llama.cpp_1.0.0+dfsg-1.debian.tar.xz

-----BEGIN PGP SIGNATURE-----

iQIzBAEBCgAdFiEEQZ9+mkfDq5UZ8bCjOZU6N95Os2sFAmsEnREACgkQOZU6N95O
s2sHNA//S2xMrG7q+v0AiYhc6ZMmSwCiDd8HrKCIX4zZYsk02RoIEN7nQJX37l9Q
4FMkxnIdqigcq/n9eumwsa0ls/c82M0DJXAjEgubjAizKjC1CoLvNtknXh8ipzKe
Y1nQRt/nxC47ff35GLttDG1qFZ0ht5LXZQa7N2qG3UwnkACf+NIrXGZab0Y6C2j8
Fdt3PYAOtXwo6P9qgiFi9ch4rIGKSYyvSSmLgkJ5H1NCZ6OO4abKtMTvGoFnFyH6
byS7p0Un5JjLHVaCf7BSo1Z/mq82ifX31DtBZMS0eaKBy5/Y64lIT77LZGy+IB3O
SQLbAHxsYPW2PLMSYDo0rEDfUO615c/7UiwEGPyBE65ZaIAQUV5rTAD/pKOymv0T
7u3es/x9nabkr7QE+NSNkr3fFxQeZF5dQ7G46Ewg9KtlG5CN6/KylikE770DJ0TK
9kGLdNaympDVKMEEgsvQ1wgHhFN/tPayQgcGfQwutvigfLpPrNO7Rf0DcRur/ejg
l32RC4Z+2RnJ3gUaMBcrH9Xd7w+xOEOxdov0oQuphjgjozDSwtG23qYIAokvT4R4
PLahPf3xwMXUCACBmbrJWDUqTypP52Vc04e7jPsAgd8iCNtJkMmKqhkekiDi/4O8
iT2FlRFekgklSyfJ+R6lbBbJnMXYrB9Piway8n8E3dPOElogJ9g=
=ZDfD
-----END PGP SIGNATURE-----
