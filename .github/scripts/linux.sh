#!/bin/sh
set -eu

distro=$1
case "$distro" in
    ubuntu-*|debian-*)
        export DEBIAN_FRONTEND=noninteractive
        apt-get update
        apt-get install -y --no-install-recommends gcc libc6-dev make pkg-config \
            libssl-dev zlib1g-dev libgtk-4-dev liblmdb-dev ca-certificates curl file ;;
    fedora-*)
        dnf -y --disablerepo=fedora-cisco-openh264 --setopt=install_weak_deps=False \
            install gcc make pkgconf-pkg-config openssl-devel zlib-devel \
            gtk4-devel lmdb-devel rpm-build tar gzip findutils ca-certificates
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
make seed
./build/whatsrey --help

bundle=whatsrey-linux-$distro-x86_64
mkdir -p "build/dist/$bundle/assets"
cp build/whatsrey build/seed_emoji README.md "build/dist/$bundle/"
cp -R assets/hicolor assets/emojis.tsv "build/dist/$bundle/assets/"
tar -czf "build/dist/$bundle.tar.gz" -C build/dist "$bundle"

case "$distro" in
    ubuntu-*|debian-*)
        d=build/deb
        mkdir -p "$d/DEBIAN" "$d/usr/bin" "$d/usr/share/applications" "$d/usr/share/icons/hicolor/256x256/apps" "$d/usr/share/icons/hicolor/scalable/actions" "$d/usr/share/whatsrey"
        cp build/whatsrey "$d/usr/bin/whatsrey"
        cp build/seed_emoji "$d/usr/bin/whatsrey-seed-emoji"
        cp assets/emojis.tsv "$d/usr/share/whatsrey/emojis.tsv"
        cp assets/hicolor/256x256/apps/com.rey.whatsrey.png "$d/usr/share/icons/hicolor/256x256/apps/"
        cp assets/hicolor/scalable/actions/*.svg "$d/usr/share/icons/hicolor/scalable/actions/"
        printf '[Desktop Entry]\nName=WhatsRey\nGenericName=WhatsApp Client\nExec=/usr/bin/whatsrey\nIcon=com.rey.whatsrey\nType=Application\nTerminal=false\nStartupWMClass=WhatsRey\nKeywords=whatsapp;whatsrey;chat;messaging;\nCategories=Network;InstantMessaging;\n' > "$d/usr/share/applications/com.rey.whatsrey.desktop"
        printf '#!/bin/sh\nset -e\ncommand -v update-desktop-database >/dev/null && update-desktop-database -q /usr/share/applications || true\ncommand -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true\n' > "$d/DEBIAN/postinst"
        chmod 755 "$d/DEBIAN/postinst"
        printf 'Package: whatsrey\nVersion: 0.1.0\nArchitecture: amd64\nMaintainer: WhatsRey\nDepends: libgtk-4-1, liblmdb0, libssl3t64 | libssl3, zlib1g\nDescription: Native C11 WhatsApp Multi-Device desktop client\n' > "$d/DEBIAN/control"
        dpkg-deb --root-owner-group --build "$d" "build/dist/whatsrey-linux-$distro-x86_64.deb"
        ;;
    fedora-*)
        r=$(pwd)/build/rpm
        mkdir -p "$r/BUILD" "$r/RPMS" "$r/SOURCES" "$r/SPECS" "$r/SRPMS"
        printf 'Name: whatsrey\nVersion: 0.1.0\nRelease: 1\nSummary: Native C11 WhatsApp Multi-Device desktop client\nLicense: MIT\nRequires: gtk4, lmdb-libs, openssl-libs, zlib-ng-compat\n%%description\nNative C11 WhatsApp Multi-Device desktop client.\n%%install\nmkdir -p %%{buildroot}/usr/bin %%{buildroot}/usr/share/applications %%{buildroot}/usr/share/icons/hicolor/256x256/apps %%{buildroot}/usr/share/icons/hicolor/scalable/actions %%{buildroot}/usr/share/whatsrey\ncp %s/build/whatsrey %%{buildroot}/usr/bin/whatsrey\ncp %s/build/seed_emoji %%{buildroot}/usr/bin/whatsrey-seed-emoji\ncp %s/assets/emojis.tsv %%{buildroot}/usr/share/whatsrey/emojis.tsv\ncp %s/assets/hicolor/256x256/apps/com.rey.whatsrey.png %%{buildroot}/usr/share/icons/hicolor/256x256/apps/\ncp %s/assets/hicolor/scalable/actions/*.svg %%{buildroot}/usr/share/icons/hicolor/scalable/actions/\nprintf "[Desktop Entry]\\nName=WhatsRey\\nGenericName=WhatsApp Client\\nExec=/usr/bin/whatsrey\\nIcon=com.rey.whatsrey\\nType=Application\\nTerminal=false\\nStartupWMClass=WhatsRey\\nKeywords=whatsapp;whatsrey;chat;messaging;\\nCategories=Network;InstantMessaging;\\n" > %%{buildroot}/usr/share/applications/com.rey.whatsrey.desktop\n%%post\ncommand -v update-desktop-database >/dev/null && update-desktop-database -q /usr/share/applications || true\ncommand -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor || true\n%%files\n/usr/bin/whatsrey\n/usr/bin/whatsrey-seed-emoji\n/usr/share/whatsrey/emojis.tsv\n/usr/share/applications/com.rey.whatsrey.desktop\n/usr/share/icons/hicolor/256x256/apps/com.rey.whatsrey.png\n/usr/share/icons/hicolor/scalable/actions/*.svg\n' "$(pwd)" "$(pwd)" "$(pwd)" "$(pwd)" "$(pwd)" > "$r/SPECS/whatsrey.spec"
        rpmbuild --define "_topdir $r" -bb "$r/SPECS/whatsrey.spec"
        cp "$r/RPMS/x86_64/"*.rpm "build/dist/whatsrey-linux-$distro-x86_64.rpm"
        ;;
esac

if [ "$distro" = "ubuntu-24.04" ]; then
    ad=build/AppDir
    mkdir -p "$ad/usr/bin" "$ad/usr/share/icons/hicolor/scalable/actions" "$ad/usr/share/whatsrey"
    cp build/whatsrey build/seed_emoji "$ad/usr/bin/"
    cp assets/emojis.tsv "$ad/usr/share/whatsrey/emojis.tsv"
    cp assets/hicolor/scalable/actions/*.svg "$ad/usr/share/icons/hicolor/scalable/actions/"
    cp assets/hicolor/256x256/apps/com.rey.whatsrey.png "$ad/com.rey.whatsrey.png"
    printf '[Desktop Entry]\nName=WhatsRey\nGenericName=WhatsApp Client\nExec=whatsrey\nIcon=com.rey.whatsrey\nType=Application\nTerminal=false\nStartupWMClass=WhatsRey\nKeywords=whatsapp;whatsrey;chat;messaging;\nCategories=Network;InstantMessaging;\n' > "$ad/com.rey.whatsrey.desktop"
    printf '#!/bin/sh\nHERE="$(dirname "$0")"\nexport XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"\n"$HERE/usr/bin/seed_emoji" "$HERE/usr/share/whatsrey/emojis.tsv" >/dev/null 2>&1 || true\nexec "$HERE/usr/bin/whatsrey" "$@"\n' > "$ad/AppRun"
    chmod +x "$ad/AppRun"
    curl -fsSL -o build/appimagetool https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
    chmod +x build/appimagetool
    ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 build/appimagetool "$ad" "build/dist/whatsrey-linux-x86_64.AppImage"
fi
