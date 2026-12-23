#!/bin/sh
# Builds mkdnet, Tailscale for the game: tailnet/build.sh [mac|windows]. Needs Go 1.27 or newer; fetches Tailscale's code the first time.
set -e
cd "$(dirname "$0")"
OUT=../mkdnet FLAGS="-s -w"
case "$1" in
    windows) export GOOS=windows GOARCH=amd64; OUT=${2:-../mkdnet.exe}; FLAGS="$FLAGS -H=windowsgui" ;;
    mac) export GOOS=darwin GOARCH=arm64; OUT=${2:-$OUT} ;;
esac
# parts of Tailscale that a game does not use
TAGS=ts_omit_ssh,ts_omit_drive,ts_omit_taildrop,ts_omit_serve,ts_omit_webclient,ts_omit_aws,ts_omit_kube,ts_omit_tpm,ts_omit_capture,ts_omit_debug,ts_omit_relayserver,ts_omit_appconnectors,ts_omit_advertiseexitnode,ts_omit_advertiseroutes,ts_omit_useexitnode,ts_omit_exitnodehealth,ts_omit_tailnetlock,ts_omit_clientupdate,ts_omit_systray,ts_omit_synology,ts_omit_bird,ts_omit_iptables,ts_omit_networkmanager,ts_omit_resolved,ts_omit_dbus,ts_omit_syslog,ts_omit_cloud,ts_omit_posture,ts_omit_wakeonlan,ts_omit_acme,ts_omit_captiveportal,ts_omit_netlog,ts_omit_c2n,ts_omit_doctor,ts_omit_qrcodes,ts_omit_outboundproxy,ts_omit_peerapiserver,ts_omit_peerapiclient,ts_omit_webbrowser,ts_omit_completion,ts_omit_cli,ts_omit_tap
CGO_ENABLED=0 go build -tags "$TAGS" -trimpath -ldflags="$FLAGS" -o "$OUT" .
