#!/bin/zsh
# Tests mkdnet on a made-up Tailscale network on this computer. Tailscale's own test server needs a few modules more than the program
# itself, so they are looked up in a copy of go.mod.
cd ${0:A:h}; mkdir -p ../tmp
[[ -e ../tmp/test.mod ]] || { cp go.mod ../tmp/test.mod; cp go.sum ../tmp/test.sum; }
go test -mod=mod -modfile=../tmp/test.mod -c -o ../tmp/nettest . && ../tmp/nettest -test.v
