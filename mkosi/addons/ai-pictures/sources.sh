# What the professor's pictures add-on is built from (sourced by build.sh).
# GitHub's tarballs of two pinned commits, checked by SHA-256 (each fetched
# twice on 17 Dec 2026 with the same checksum): stable-diffusion.cpp (MIT)
# and the ggml it names as its submodule (MIT). Its other submodules (the web
# page, WebP/WebM, NVIDIA's CUTLASS) aren't used. A new version: change both
# commits (ggml: `git ls-tree COMMIT ggml` in stable-diffusion.cpp) and both
# checksums, and DRIVER_VERSION in addon.conf.
SD_COMMIT=25168e5e7ed004ebe3de90a877b0b1bd98217a91
SD_URL="https://codeload.github.com/leejet/stable-diffusion.cpp/tar.gz/$SD_COMMIT"
SD_SHA256=516bd7f1b26763fb6feb950b149a9cd5ab8da7cc8402d432992ed49cc6382803
GGML_COMMIT=5db9ef67837ac4595b7d1470ef8070bf6c69b0f3
GGML_URL="https://codeload.github.com/leejet/ggml/tar.gz/$GGML_COMMIT"
GGML_SHA256=9b750f9b93c1ff1e56f5d0d02a96d6800f8508601e53404b30d16f99e1b0f9f2
