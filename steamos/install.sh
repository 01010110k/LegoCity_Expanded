#!/bin/bash
# LegoCity Expanded on SteamOS. Run on the Steam Deck / Steam Machine, game closed:
#   bash install.sh <folder with Setup.exe and the .lcupak files>     full install
#   bash install.sh --tweaks                                         only steps 2 and 3 (the mod is already installed)
# lcufast.dll, cabinet.dll and rebase.py must be next to this script.
# GAME, PFX and PROTON can be set in the environment when the defaults do not fit.
set -e
H=$(cd "$(dirname "$0")" && pwd)
S=$HOME/.local/share/Steam/steamapps
GAME=${GAME:-$S/common/LEGO City Undercover}; PFX=${PFX:-$S/compatdata/578330/pfx}; PROTON=${PROTON:-$S/common/Proton 11.0}
pgrep -x LEGOLCUR_DX11.e >/dev/null && { echo "Close the game first."; exit 1; }
[ -f "$PFX/user.reg" ] || { echo "No Proton prefix: start the game once, close it, run this again."; exit 1; }

if [ "$1" != --tweaks ]; then
  # 1. Setup.exe under Proton, in a sandbox: no network, home hidden, only the game folder is writable.
  #    Setup maps the game's exe at 0x140000000, where Wine has put Setup itself: a rebased copy leaves it free.
  #    Wine's cabinet.dll has no Compression API (LZMS): ours provides the three calls Setup makes.
  P=$(cd "$1" && pwd); T=$(mktemp -d "$HOME/lcu-setup.XXXX"); trap 'rm -rf "$T"' EXIT
  mkdir "$T/pay" "$T/wt" "$T/log"; ln "$P"/*.lcupak* "$T/pay/" 2>/dev/null || cp "$P"/*.lcupak* "$T/pay/"
  cp "$H/cabinet.dll" "$T/pay/"; python3 -I "$H/rebase.py" "$P/Setup.exe" "$T/pay/Setup.exe" 200000000
  touch "$T/log/setup.log"; tail -f "$T/log/setup.log" & TAIL=$!
  bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --tmpfs /run --tmpfs /home --unshare-all --die-with-parent --clearenv \
   --ro-bind "$PROTON/files" /home/proton --bind "$GAME" /home/game --ro-bind "$T/pay" /home/payload --bind "$T/wt" /home/wt --bind "$T/log" /home/log \
   --setenv HOME /home/wt --setenv WINEPREFIX /home/wt/pfx --setenv PATH /home/proton/bin:/usr/bin --setenv WINEDEBUG -all --setenv LANG en_US.UTF-8 \
   --setenv LD_LIBRARY_PATH /home/proton/lib/x86_64-linux-gnu:/home/proton/lib --setenv WINEDLLOVERRIDES "mscoree,mshtml=" --chdir /home/wt \
   bash -c 'wine wineboot -u; WINEDLLOVERRIDES="cabinet=n;mscoree,mshtml=" wine "Z:\\home\\payload\\Setup.exe" /silent "/dir=Z:\\home\\game" "/payload=Z:\\home\\payload" /foreign=cancel /saves=0 /noregister "/log=Z:\\home\\log\\setup.log"; echo $? > /home/log/exit; wineserver -k' >/dev/null 2>&1 || true
  sleep 1; kill $TAIL; R=$(cat "$T/log/exit" 2>/dev/null || echo interrupted)
  [ "$R" = 0 ] || { echo "Setup FAILED: $R"; exit 1; }
fi

# 2. Let Proton load the mod's dinput8.dll and d3d11.dll (same as WINEDLLOVERRIDES in the launch options)
if ! grep -q 'AppDefaults\\\\LEGOLCUR_DX11.exe\\\\DllOverrides' "$PFX/user.reg"; then
  cp -p "$PFX/user.reg" "$PFX/user.reg.before-lcumod"
  printf '\n[Software\\\\Wine\\\\AppDefaults\\\\LEGOLCUR_DX11.exe\\\\DllOverrides] %s\n"d3d11"="native,builtin"\n"dinput8"="native,builtin"\n' "$(date +%s)" >> "$PFX/user.reg"
fi
# 3. lcufast.dll (only with the graphics pack)
if [ -f "$GAME/d3dx.ini" ]; then
  cp "$H/lcufast.dll" "$GAME/"
  if ! grep -q '^proxy_d3d11=lcufast.dll' "$GAME/d3dx.ini"; then
    cp -p "$GAME/d3dx.ini" "$GAME/d3dx.ini.before-lcufast"
    sed -i 's/^;proxy_d3d11=.*/proxy_d3d11=lcufast.dll/' "$GAME/d3dx.ini"
    grep -q '^proxy_d3d11=lcufast.dll' "$GAME/d3dx.ini" || { echo "no ;proxy_d3d11= line in d3dx.ini"; exit 1; }
  fi
fi
echo "DONE"
