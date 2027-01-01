#!/usr/bin/env bash
set -euo pipefail

sh .github/scripts/line-limit.sh
make clean
make -j2
make test
make seed

stage=build/dist/windows
prefix=/ucrt64
pixbuf=lib/gdk-pixbuf-2.0/2.10.0/loaders
mkdir -p "$stage/bin" "$stage/$pixbuf" "$stage/share/glib-2.0" "$stage/share/icons"
cp build/whatsrey.exe build/seed_emoji.exe "$stage/bin/"
cp -R assets "$stage/bin/"
cp README.md "$stage/"
cp "$prefix/bin/gdk-pixbuf-query-loaders.exe" "$stage/bin/"
cp "$prefix/$pixbuf/"*.dll "$stage/$pixbuf/"
cp -R "$prefix/share/glib-2.0/schemas" "$stage/share/glib-2.0/"
glib-compile-schemas "$stage/share/glib-2.0/schemas"
cp -R "$prefix/share/icons/Adwaita" "$prefix/share/icons/hicolor" "$stage/share/icons/"
if [[ -d "$prefix/share/Adwaita" ]]; then
    cp -R "$prefix/share/Adwaita" "$stage/share/"
fi

# Follow PE imports (including pixbuf plug-ins); do not copy Windows system DLLs.
queue=("$stage/bin/"*.exe "$stage/$pixbuf/"*.dll)
for ((i=0; i<${#queue[@]}; i++)); do
    imports=$(objdump -p "${queue[i]}" | awk '/DLL Name:/ {print $3}')
    for dll in $imports; do
        if [[ -f "$prefix/bin/$dll" && ! -f "$stage/bin/$dll" ]]; then
            cp "$prefix/bin/$dll" "$stage/bin/"
            queue+=("$stage/bin/$dll")
        fi
    done
done

# Keep package provenance and license texts with the redistributed DLLs.
mkdir -p "$stage/licenses"
{
    for file in "${queue[@]}"; do
        name=${file##*/}
        if [[ "$file" == *"/$pixbuf/"* ]]; then
            pacman -Qoq "$prefix/$pixbuf/$name"
        elif [[ -f "$prefix/bin/$name" ]]; then
            pacman -Qoq "$prefix/bin/$name"
        fi
    done
    pacman -Qoq "$prefix/share/icons/Adwaita/index.theme" "$prefix/share/icons/hicolor/index.theme"
    printf '%s\n' mingw-w64-ucrt-x86_64-adwaita-icon-theme-legacy mingw-w64-ucrt-x86_64-nsis
} | sort -u > "$stage/licenses/packages"
while IFS= read -r package; do
    pacman -Q "$package"
    docs="$prefix/share/licenses/${package#mingw-w64-ucrt-x86_64-}"
    if [[ -d "$docs" ]]; then cp -RL "$docs" "$stage/licenses/"; fi
done < "$stage/licenses/packages" > "$stage/licenses/versions.txt"
mv "$stage/licenses/packages" "$stage/licenses/packages.txt"

app_name=$(awk '/^#define APP_NAME[[:space:]]/ {gsub(/"/,"",$3); print $3}' src/config/app.h)
test -n "$app_name"
makensis "-DAPP_NAME=$app_name" .github/windows/setup.nsi
