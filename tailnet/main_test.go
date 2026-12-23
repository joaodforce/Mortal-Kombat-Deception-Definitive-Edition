package main

import (
	"bufio"
	"crypto/tls"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"strings"
	"testing"
	"time"

	"tailscale.com/derp/derpserver"
	"tailscale.com/net/netns"
	"tailscale.com/net/stun/stuntest"
	"tailscale.com/tailcfg"
	"tailscale.com/tstest/integration/testcontrol"
	"tailscale.com/types/key"
	"tailscale.com/types/logger"
	"tailscale.com/types/nettype"
)

// Tailscale's meeting place on this computer, after RunDERPAndSTUN in Tailscale's own tests.
func relay(t *testing.T) *tailcfg.DERPMap {
	d := derpserver.New(key.NewNode(), logger.Discard)
	h := httptest.NewUnstartedServer(derpserver.Handler(d))
	h.Config.TLSNextProto = make(map[string]func(*http.Server, *tls.Conn, http.Handler))
	h.Config.ErrorLog = logger.StdLogger(logger.Discard)
	h.StartTLS()
	at, done := stuntest.ServeWithPacketListener(t, nettype.Std{})
	t.Cleanup(func() { h.CloseClientConnections(); h.Close(); d.Close(); done() })
	return &tailcfg.DERPMap{Regions: map[tailcfg.DERPRegionID]*tailcfg.DERPRegion{1: {RegionID: 1, RegionCode: "test", Nodes: []*tailcfg.DERPNode{{
		Name: "t1", RegionID: 1, HostName: "127.0.0.1", IPv4: "127.0.0.1", IPv6: "none", STUNPort: at.Port,
		DERPPort: h.Listener.Addr().(*net.TCPAddr).Port, InsecureForTests: true, STUNTestIP: "127.0.0.1"}}}}}
}

func network(t *testing.T) string { return control(t, false).HTTPTestServer.URL }
func control(t *testing.T, ask bool) *testcontrol.Server {
	netns.SetEnabled(false)
	c := &testcontrol.Server{DERPMap: relay(t), Logf: logger.Discard, RequireAuth: ask}
	c.HTTPTestServer = httptest.NewUnstartedServer(c)
	c.HTTPTestServer.Start()
	t.Cleanup(c.HTTPTestServer.Close)
	return c
}

// A network that wants the player to sign in on a page: we are told the page, and are on once that is done.
func TestSignIn(t *testing.T) {
	c := control(t, true)
	p := start(t, t.TempDir(), c.HTTPTestServer.URL, true)
	page := p.wait(t, "url ")
	if !c.CompleteAuth(page) {
		t.Fatalf("not a page to sign in at: %s", page)
	}
	p.wait(t, "ip ")
	p.in.Close()
	<-p.done
}

// MKDNET_SERVE=file: keeps such a network up for whole games to play over, until the file is gone. Its address is written there.
func TestServe(t *testing.T) {
	file := os.Getenv("MKDNET_SERVE")
	if file == "" {
		t.Skip()
	}
	os.WriteFile(file, []byte(network(t)), 0600)
	for range 1200 {
		if _, err := os.Stat(file); err != nil {
			return
		}
		time.Sleep(100 * time.Millisecond)
	}
}

type player struct {
	in    *io.PipeWriter
	lines chan string
	done  chan error
}

func start(t *testing.T, dir, control string, login bool) *player {
	r, w := io.Pipe()
	or, ow := io.Pipe()
	p := &player{in: w, lines: make(chan string, 100), done: make(chan error, 1)}
	go func() {
		p.done <- run(options{dir: dir, name: "Test", control: control, login: login, in: r, out: ow, logf: logger.Discard})
	}()
	go func() {
		for s := bufio.NewScanner(or); s.Scan(); {
			p.lines <- s.Text()
		}
	}()
	return p
}
func (p *player) wait(t *testing.T, what string) string {
	t.Helper()
	for end := time.After(30 * time.Second); ; {
		select {
		case l := <-p.lines:
			if v, ok := strings.CutPrefix(l, what); ok {
				return strings.TrimSpace(v)
			}
		case err := <-p.done:
			p.done <- err
			t.Fatalf("ended while waiting for %q: %v", what, err)
		case <-end:
			t.Fatalf("no %q", what)
		}
	}
}

// Two games on a made-up Tailscale network: packets come through both ways with the right address, the identity is kept,
// a computer that never signed in stays off, and signing out forgets it.
func TestTwoPlayers(t *testing.T) {
	url := network(t)
	dirs := [2]string{t.TempDir(), t.TempDir()}

	never := start(t, dirs[0], url, false)
	never.wait(t, "off")

	var p [2]*player
	var game [2]*net.UDPConn
	var ip [2]netip.Addr
	for i := range p {
		p[i] = start(t, dirs[i], url, true)
		to := "127.0.0.1:" + p[i].wait(t, "port ")
		ip[i] = netip.MustParseAddr(p[i].wait(t, "ip "))
		a, _ := net.ResolveUDPAddr("udp4", to)
		game[i], _ = net.DialUDP("udp4", nil, a)
	}
	game[1].Write(make([]byte, 6)) // an empty one only says where the game is
	send := func(from, to int, text string) (string, []byte) {
		b := make([]byte, 600)
		a := ip[to].As4()
		pkt := append(append(a[:], 26004>>8, 26004&255), text...)
		for try := 0; try < 100; try++ {
			game[from].Write(pkt)
			game[to].SetReadDeadline(time.Now().Add(200 * time.Millisecond))
			if n, err := game[to].Read(b); err == nil {
				return string(b[6:n]), b[:6]
			}
		}
		t.Fatal("nothing arrived")
		return "", nil
	}
	for i := range 2 {
		got, who := send(i, 1-i, "hello")
		if from := netip.AddrFrom4([4]byte(who[:4])); got != "hello" || from != ip[i] || int(who[4])<<8|int(who[5]) != gamePort {
			t.Fatalf("got %q from %v", got, who)
		}
	}
	var took time.Duration
	for range 200 {
		at := time.Now()
		send(0, 1, "x")
		took += time.Since(at)
	}
	t.Logf("a packet takes %v", took/200)

	p[0].in.Close() // the game ends, and starts again
	if err := <-p[0].done; err != nil {
		t.Fatal(err)
	}
	p[0] = start(t, dirs[0], url, false)
	if again := p[0].wait(t, "ip "); again != ip[0].String() {
		t.Fatalf("another address: %s", again)
	}
	io.WriteString(p[0].in, "logout\n")
	p[0].wait(t, "off")
	<-p[0].done
	start(t, dirs[0], url, false).wait(t, "off")
}
