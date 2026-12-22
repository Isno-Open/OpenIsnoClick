#!/bin/bash
# Compile un pilote avec son essai sur le poste, et le lance. Rend 99 si rien ne se compile.
# try.sh <pilote officiel> <colle> <essai> <racine des sources> <exécutable>
set -u
vendor="$(cd "$1" && pwd)" || exit 99   # la compilation change de dossier
root="$(cd "$4" && pwd)" || exit 99
common=(-std=gnu17 -fsanitize=address,undefined -g -I "$root/plugin" -I "$root/plugin/mikrosdk" -I "$root/clicks" -isystem "$vendor/include"
        -include "$root/plugin/mikrosdk/preinit.h" -DPREINIT_SUPPORTED)
objects="$5.d"; mkdir -p "$objects"; rm -f "$objects"/*.o
# Comme build_plugin.py : les avertissements du code officiel ne nous arrêtent pas, les nôtres oui.
(cd "$objects" && cc "${common[@]}" -w -c "$vendor"/src/*.c) || exit 99
cc "${common[@]}" -Wall -Wextra -Werror "$3" "$2" "$root/plugin/mikrosdk/mikrosdk.c" "$objects"/*.o -lm -o "$5" || exit 99
timeout 10 "$5"
