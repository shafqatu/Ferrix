#!/bin/sh
# scripts/build-addon.sh runs this on the build VM after the DKMS package is
# unpacked, before its modules are built: R = the throwaway build root,
# KVER = the image's kernel.
#
# Debian 13's kernel (6.12.118) has the fourth argument of
# pci_resize_resource() (exclude_bars, from Linux 6.18, backported to 6.12.y),
# and Debian's nvidia-open 550.163.01 still calls it with three, so its
# resizable-BAR code doesn't compile ("too few arguments to function
# 'pci_resize_resource'", found 3 Dec 2026). NVIDIA's newer drivers pass 0:
# no BARs to leave alone, this code releases BAR1 and BAR3 itself first.
# Applied only when the kernel's header has the new argument.
set -eu
hdr=$(ls "$R"/usr/src/linux-headers-*-common/include/linux/pci.h 2>/dev/null | head -n 1)
for src in "$R"/usr/src/nvidia-current-open-*/nvidia/nv-pci.c; do
    [ -f "$src" ] && [ -n "$hdr" ] || continue
    if grep -q 'exclude_bars' "$hdr" && grep -q 'pci_resize_resource(pci_dev, NV_GPU_BAR1, requested_size);' "$src"; then
        sed -i 's/pci_resize_resource(pci_dev, NV_GPU_BAR1, requested_size);/pci_resize_resource(pci_dev, NV_GPU_BAR1, requested_size, 0);/' "$src"
        echo "  fixed $(basename "$(dirname "$(dirname "$src")")")/nvidia/nv-pci.c for $KVER's pci_resize_resource(..., exclude_bars)"
    fi
done
