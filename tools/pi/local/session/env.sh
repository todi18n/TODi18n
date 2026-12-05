# Source me. Everything a parallel TOD-parity session owns lives under these names. A session does NOT edit this file:
# it puts its own values in env.local.sh next to it (git-ignored), e.g.
#   export S=s21 SD_ORIG=:217 SD_PORT=:218 SW=$HOME/s21-work SB=$HOME/build/hotd2-s21 SR=$HOME/projects/hotd2-re-s21
# (NO_ENV_LOCAL=1 skips env.local.sh: manual_port.sh sets its own names and must not inherit another session's.)
# Never reuse a name that another live session holds (see PARALLEL-SESSIONS.md). Without env.local.sh the s15 defaults apply.
[ -z "$NO_ENV_LOCAL" ] && [ -f "$(dirname "${BASH_SOURCE[0]:-$0}")/env.local.sh" ] && . "$(dirname "${BASH_SOURCE[0]:-$0}")/env.local.sh"
export S=${S:-s15}                          # session tag
export SD_ORIG=${SD_ORIG:-:137} SD_PORT=${SD_PORT:-:138}   # private Xephyr displays (original / port)
export SW=${SW:-$HOME/s15-work}             # scratch, screenshots, ctl socket, private wine prefix + install
export SB=${SB:-$HOME/build/hotd2-s15}      # cmake build dir
export SR=${SR:-$HOME/projects/hotd2-re-s15}  # this worktree
export WINEPREFIX=$SW/wprefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
export WINE_BIN=$HOME/tod-work/wine/bin   # shared, read-only Wine install
export HOTD2_CTL=$SW/ctl.sock
export PY=$HOME/tod-work/xvenv/bin/python
# Run a command with the ownership tag set (children, incl. wine, inherit it).
tagged() { TOD_SESSION=$S "$@"; }   # ONLY this wrapper sets the tag, so shells that source env.sh are never matched
# PIDs owned by this session = processes whose environment has exactly TOD_SESSION=$S. Nothing else is ever signalled.
mypids() {
  local p
  for p in /proc/[0-9]*; do
    [ -O "$p" ] || continue                      # only our own uid
    p=${p#/proc/}; [ "$p" = "$$" ] && continue
    { tr '\0' '\n' < /proc/$p/environ | grep -qx "TOD_SESSION=$S" && echo $p; } 2>/dev/null
  done
}
