#!/usr/bin/env bash
# blobby-check.sh — read-only readiness check for hosting a Blobby Volley 2 server.
#
#   bash blobby-check.sh [your-game-domain] [--show-ips] [--offline] [--port N]
#
# What it does NOT do:
#   - write, create, install, start, stop or change anything (no files, no temp files)
#   - use sudo or ask for passwords
#   - read environment variables, keys, tokens, config files or anything in home folders
# IP addresses are masked unless you pass --show-ips, so the output is safe to paste.
# --offline skips the one outside request (public-IP lookup).

set -u
umask 077
PORT=1234
DOMAIN=""
SHOW=0; OFFLINE=0
while [ $# -gt 0 ]; do
  case "$1" in
    --show-ips) SHOW=1 ;;
    --offline)  OFFLINE=1 ;;
    --port)     shift; PORT="${1:-1234}" ;;
    -h|--help)  sed -n '2,11p' "$0"; exit 0 ;;
    *)          DOMAIN="$1" ;;
  esac
  shift
done
case "$PORT" in ''|*[!0-9]*) echo "bad --port"; exit 1 ;; esac

have() { command -v "$1" >/dev/null 2>&1; }
ok=0; warn=0; bad=0
pass() { ok=$((ok+1));   printf '  \033[32mok\033[0m    %s\n' "$*"; }
note() { warn=$((warn+1)); printf '  \033[33mcheck\033[0m %s\n' "$*"; }
fail() { bad=$((bad+1));  printf '  \033[31mno\033[0m    %s\n' "$*"; }
info() { printf '        %s\n' "$*"; }
head1() { printf '\n\033[1m%s\033[0m\n' "$*"; }
mask() { # 203.0.113.45 -> 203.0.x.x ; IPv6 -> first block only
  [ "$SHOW" = 1 ] && { echo "$1"; return; }
  case "$1" in
    *:*) echo "${1%%:*}:…" ;;
    *.*.*.*) echo "$1" | awk -F. '{print $1"."$2".x.x"}' ;;
    *) echo "$1" ;;
  esac
}
is_private() {
  case "$1" in
    10.*|192.168.*|127.*|169.254.*|172.1[6-9].*|172.2[0-9].*|172.3[01].*|100.6[4-9].*|100.[7-9][0-9].*|100.1[01][0-9].*|100.12[0-7].*) return 0 ;;
  esac
  return 1
}

echo "Blobby Volley 2 server check (read-only)   port $PORT/udp   domain ${DOMAIN:-(none given)}"

# ---------------------------------------------------------------- machine
head1 "Machine"
OS="unknown"
[ -r /etc/os-release ] && OS=$(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-unknown}")
info "OS       $OS"
info "kernel   $(uname -r) ($(uname -m))"
CPUS=$(nproc 2>/dev/null || echo "?")
MEM=$(awk '/MemTotal/ {printf "%.1f", $2/1048576}' /proc/meminfo 2>/dev/null)
MEMA=$(awk '/MemAvailable/ {printf "%.1f", $2/1048576}' /proc/meminfo 2>/dev/null)
DISK=$(df -h / 2>/dev/null | awk 'NR==2 {print $4" free of "$2}')
LOAD=$(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)
info "CPU      $CPUS cores, load $LOAD"
info "memory   ${MEM:-?} GB total, ${MEMA:-?} GB available"
info "disk /   ${DISK:-?}"
if [ "${CPUS:-0}" != "?" ] && [ "${CPUS:-0}" -ge 1 ] && awk "BEGIN{exit !(${MEMA:-0} >= 0.2)}"; then
  pass "enough for a Blobby server (it needs very little: ~1 core, <100 MB)"
else
  note "could not confirm free memory/CPU"
fi
case "$OS" in
  *Debian*|*Ubuntu*|*Raspbian*|*Mint*) pass "Debian-family OS: 'blobby-server' is in the normal package list" ;;
  *) note "not Debian/Ubuntu: you'd build blobby-server from source or use a container" ;;
esac

# ---------------------------------------------------------------- blobby itself
head1 "Blobby Volley software"
if have blobby-server; then
  pass "blobby-server is installed at $(command -v blobby-server)"
else
  info "blobby-server is not installed (that's fine before setup)"
fi
if have dpkg-query; then
  V=$(dpkg-query -W -f='${Status} ${Version}' blobby-server 2>/dev/null)
  case "$V" in *"install ok installed"*) info "installed package version: ${V##* }" ;; esac
fi
if have apt-cache; then
  C=$(apt-cache policy blobby-server 2>/dev/null | awk '/Candidate:/ {print $2}')
  if [ -n "$C" ] && [ "$C" != "(none)" ]; then
    pass "package available from your sources: blobby-server $C"
    info "every player's game must be the same version line (e.g. all 1.1.x)"
  else
    note "apt doesn't list blobby-server (sources may need 'universe' on Ubuntu, or the package list is old)"
  fi
fi
if have systemctl; then
  U=$(systemctl list-units --all --no-legend --no-pager 2>/dev/null | grep -i blobby | awk '{print $1" "$3"/"$4}')
  [ -n "$U" ] && info "systemd units: $U" || info "no systemd unit for blobby yet"
fi
if have docker; then
  if D=$(docker ps --format '{{.Image}} {{.Names}}' 2>/dev/null); then
    B=$(echo "$D" | grep -i blobby)
    info "docker: available, $(echo "$D" | grep -c . ) container(s) running${B:+, blobby: $B}"
  else
    info "docker: installed, but this user can't list containers (no sudo used)"
  fi
fi

# ---------------------------------------------------------------- port
head1 "Port $PORT"
if have ss; then
  L=$(ss -Hlunp 2>/dev/null | awk -v p=":$PORT" '$5 ~ p"$" {print $1" "$5" "$7}')
  T=$(ss -Hltnp 2>/dev/null | awk -v p=":$PORT" '$4 ~ p"$" {print $1" "$4" "$6}')
  [ -z "$L" ] && L=$(ss -Hlun 2>/dev/null | awk -v p=":$PORT" '$4 ~ p"$" || $5 ~ p"$"')
  if [ -n "$L" ]; then
    if echo "$L" | grep -qi blobby; then pass "blobby is listening on UDP $PORT"
    else note "something is already using UDP $PORT: $(echo "$L" | head -1)"; fi
  else
    pass "UDP $PORT is free on this machine"
  fi
  [ -n "$T" ] && info "TCP $PORT is also in use: $(echo "$T" | head -1)"
  P=$(ss -Hltun 2>/dev/null | awk '{n=split($5,a,":"); print $1"/"a[n]}' | sort -u | tr '\n' ' ')
  info "listening now: ${P:-none}"
else
  note "'ss' not found, can't list ports"
fi

# ---------------------------------------------------------------- firewall
head1 "Firewall (read-only peek, no sudo)"
FW=0
if [ -r /etc/ufw/ufw.conf ]; then
  FW=1
  if grep -qi '^ENABLED=yes' /etc/ufw/ufw.conf; then
    note "ufw is ON: UDP $PORT must be allowed (with sudo: ufw allow $PORT/udp)"
    if have ufw; then
      R=$(ufw status 2>/dev/null)
      if [ -n "$R" ]; then echo "$R" | grep -q "$PORT/udp\|$PORT " && pass "ufw rule for $PORT exists" || note "no ufw rule for $PORT yet"
      else info "can't read ufw rules without root"; fi
    fi
  else
    pass "ufw is installed but off"
  fi
fi
if have firewall-cmd; then
  FW=1
  S=$(firewall-cmd --state 2>/dev/null)
  [ "$S" = "running" ] && note "firewalld is running: allow $PORT/udp in it" || info "firewalld not running (or needs root to ask)"
fi
if have nft; then
  if N=$(nft list ruleset 2>/dev/null); then
    FW=1
    [ -z "$N" ] && pass "nftables: no rules loaded" || info "nftables has rules ($(echo "$N" | grep -c . ) lines); look for $PORT there"
  else
    info "nftables rules need root to read"
  fi
fi
[ "$FW" = 0 ] && info "no host firewall found or readable"

# ---------------------------------------------------------------- network
head1 "Network"
LIP=""
have ip && LIP=$(ip -4 route get 1.1.1.1 2>/dev/null | awk '{for(i=1;i<NF;i++) if($i=="src") print $(i+1)}')
[ -z "$LIP" ] && LIP=$(hostname -I 2>/dev/null | awk '{print $1}')
info "local IP      $(mask "${LIP:-?}")"
PUB=""
if [ "$OFFLINE" = 0 ] && have curl; then
  PUB=$(curl -4 -fsS --max-time 6 https://api.ipify.org 2>/dev/null || curl -4 -fsS --max-time 6 https://ifconfig.me 2>/dev/null)
  info "public IP     $(mask "${PUB:-?}")"
fi
DNS=""
if [ -n "$DOMAIN" ]; then
  if have getent; then DNS=$(getent ahostsv4 "$DOMAIN" 2>/dev/null | awk 'NR==1 {print $1}')
  elif have dig; then DNS=$(dig +short A "$DOMAIN" 2>/dev/null | tail -1); fi
  if [ -n "$DNS" ]; then
    info "$DOMAIN -> $(mask "$DNS")"
    if [ -n "$PUB" ]; then
      [ "$DNS" = "$PUB" ] && pass "$DOMAIN points at this machine" \
                          || note "$DOMAIN points at a different IP than this machine (check its A record)"
    fi
  else
    note "$DOMAIN doesn't resolve (add an A record pointing at this server)"
  fi
else
  info "no domain given: pass it as the first argument to check its DNS"
fi
if [ -n "$LIP" ]; then
  if is_private "$LIP"; then
    note "this machine is behind a router (private IP): forward UDP $PORT on the router to $(mask "$LIP")"
    case "${PUB:-}" in 100.6[4-9].*|100.[7-9][0-9].*|100.1[01][0-9].*|100.12[0-7].*)
      fail "your provider uses carrier-grade NAT: port forwarding won't work from outside, use a VPS or ask for a public IPv4" ;;
    esac
  else
    pass "this machine's own address looks public (no router forwarding needed)"
  fi
fi
if have ip && ip -6 addr show scope global 2>/dev/null | grep -q inet6; then
  info "IPv6 is available too"
fi
info "note: UDP $PORT can only be tested from OUTSIDE, e.g. joining from a phone on mobile data"

# ---------------------------------------------------------------- summary
head1 "Summary"
printf '  %d ok, %d to check, %d blocking\n' "$ok" "$warn" "$bad"
if [ "$bad" -gt 0 ]; then
  echo "  Something blocks hosting from this machine. See the red lines above."
else
  echo "  Next step (this DOES change things): sudo bash blobby-setup.sh install --domain ${DOMAIN:-<your domain>}"
fi
