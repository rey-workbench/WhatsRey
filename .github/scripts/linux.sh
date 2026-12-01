#!/bin/sh
set -eu

distro=$1
case "$distro" in
    ubuntu-*|debian-*)
        export DEBIAN_FRONTEND=noninteractive
        apt-get update
        apt-get install -y --no-install-recommends gcc libc6-dev make pkg-config \
            libssl-dev zlib1g-dev libgtk-4-dev liblmdb-dev ca-certificates
        ;;
    fedora-*)
        dnf -y --disablerepo=fedora-cisco-openh264 --setopt=install_weak_deps=False \
            install gcc make pkgconf-pkg-config openssl-devel zlib-devel \
            gtk4-devel lmdb-devel tar gzip findutils ca-certificates
        ;;
    arch)
        pacman -Syu --noconfirm --needed gcc make pkgconf openssl zlib gtk4 \
            lmdb tar gzip findutils ca-certificates
        ;;
    alpine-*)
        apk add --no-cache build-base pkgconf openssl-dev zlib-dev gtk4.0-dev lmdb-dev ca-certificates
        ;;
    *) echo "Distro tidak didukung: $distro" >&2; exit 1 ;;
esac

sh .github/scripts/line-limit.sh
make clean
make -j2
make test
./build/whatsrey --help

bundle=whatsrey-linux-$distro-x86_64
mkdir -p "build/dist/$bundle/assets"
cp build/whatsrey README.md "build/dist/$bundle/"
cp -R assets/hicolor "build/dist/$bundle/assets/"
tar -czf "build/dist/$bundle.tar.gz" -C build/dist "$bundle"
