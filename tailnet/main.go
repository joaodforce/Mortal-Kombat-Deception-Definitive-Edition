// mkdnet: Tailscale inside the game, so that two players reach each other over the internet without opening a port at the router
// and without installing anything. It is tailscale.com/tsnet, which adds no network interface to the computer: the other machines of
// the player's Tailscale network reach nothing here but one UDP port, and what arrives there goes to the game and nowhere else.
//
// The game starts it and talks to it over its input and output; when the game ends, the input ends, and so does this.
//
//	mkdnet -dir folder -name name [-login]      -login: a new computer may sign in; without it, only one that has signed in before starts
//
// It says, a line each: "port N" (the UDP port on 127.0.0.1 for the game), "url https://..." (the page to sign in at), "ip 100.x.y.z"
// (running, this is our address), "user name", "off" (not signed in), "error why". It hears "logout".
//
// Packets between it and the game begin with six bytes, the other player's address and port; the rest is the game's, encrypted by it.
package main

import (
	"bufio"
	"context"
	"encoding/binary"
	"flag"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"sync/atomic"
	"time"

	"tailscale.com/ipn"
	"tailscale.com/net/netns"
	"tailscale.com/tsnet"
)

const (
	gamePort = 26004
	head     = 6
	most     = 512 // the game's largest packet has 256 bytes
)

type options struct {
	dir, name, control string
	login              bool
	in                 io.Reader
	out                io.Writer
	logf               func(string, ...any)
}

func nodeName(n string) string {
	var b strings.Builder
	for _, r := range strings.ToLower(n) {
		if r >= 'a' && r <= 'z' || r >= '0' && r <= '9' {
			b.WriteRune(r)
		} else if b.Len() > 0 && !strings.HasSuffix(b.String(), "-") {
			b.WriteByte('-')
		}
	}
	s := strings.Trim(b.String(), "-")
	if s == "" {
		return "mk-deception"
	}
	return "mk-deception-" + s[:min(len(s), 32)]
}

// run returns when the game is gone, after a sign-out, or with what went wrong.
func run(o options) error {
	var mu sync.Mutex
	say := func(format string, a ...any) {
		mu.Lock()
		defer mu.Unlock()
		fmt.Fprintln(o.out, strings.ReplaceAll(fmt.Sprintf(format, a...), "\n", " "))
	}
	ctx, stop := context.WithCancel(context.Background())
	defer stop()
	state := filepath.Join(o.dir, "tailscale")
	asked := make(chan struct{}, 1)
	go func() { // the game's wishes, and its end
		s := bufio.NewScanner(o.in)
		for s.Scan() {
			if s.Text() == "logout" {
				select {
				case asked <- struct{}{}:
				default:
				}
			}
		}
		stop()
	}()
	if _, err := os.Stat(filepath.Join(state, "tailscaled.state")); err != nil && !o.login {
		say("off")
		return nil
	}
	if err := os.MkdirAll(state, 0700); err != nil {
		return err
	}
	local, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		return err
	}
	defer local.Close()
	s := &tsnet.Server{Dir: state, Hostname: nodeName(o.name), ControlURL: o.control, Logf: o.logf, UserLogf: o.logf}
	defer s.Close()
	lc, err := s.LocalClient()
	if err != nil {
		return err
	}
	running := make(chan error, 1)
	go func() { running <- up(ctx, s, o.login, say) }()
	out := func() error {
		c, cancel := context.WithTimeout(context.Background(), 10*time.Second)
		defer cancel()
		err := lc.Logout(c)
		s.Close()
		os.RemoveAll(state)
		say("off")
		return err
	}
	select {
	case <-ctx.Done():
		return nil
	case <-asked:
		return out()
	case err := <-running:
		if ctx.Err() != nil {
			return nil
		}
		if err == errSignedOut {
			say("off")
			return nil
		}
		if err != nil {
			return err
		}
	}
	ip, _ := s.TailscaleIPs()
	far, err := s.ListenPacket("udp4", netip.AddrPortFrom(ip, gamePort).String())
	if err != nil {
		return err
	}
	defer far.Close()
	var game netip.AddrPort // whoever on this computer spoke to us last: the game, which opens a new port for each match
	var gameMu sync.Mutex
	broken := make(chan error, 2)
	go func() { // game to network
		b := make([]byte, most)
		for {
			n, from, err := local.ReadFromUDPAddrPort(b)
			if err != nil {
				broken <- err
				return
			}
			if n < head {
				continue
			}
			gameMu.Lock()
			game = from
			gameMu.Unlock()
			to := netip.AddrPortFrom(netip.AddrFrom4([4]byte(b[:4])), binary.BigEndian.Uint16(b[4:]))
			if n > head && inTailnet(to.Addr()) {
				far.WriteTo(b[head:n], net.UDPAddrFromAddrPort(to))
			}
		}
	}()
	go func() { // network to game
		b := make([]byte, head+most)
		for {
			n, from, err := far.ReadFrom(b[head:])
			if err != nil {
				broken <- err
				return
			}
			a, err := netip.ParseAddrPort(from.String())
			if err != nil || !a.Addr().Unmap().Is4() {
				continue
			}
			ip4 := a.Addr().Unmap().As4()
			copy(b, ip4[:])
			binary.BigEndian.PutUint16(b[4:], a.Port())
			gameMu.Lock()
			to := game
			gameMu.Unlock()
			if to.IsValid() {
				local.WriteToUDPAddrPort(b[:head+n], to)
			}
		}
	}()
	say("port %d", local.LocalAddr().(*net.UDPAddr).Port)
	if st, err := lc.StatusWithoutPeers(ctx); err == nil && st.Self != nil {
		if u, ok := st.User[st.Self.UserID]; ok {
			say("user %s", u.LoginName)
		}
	}
	say("ip %s", ip)
	select {
	case <-ctx.Done():
		return nil
	case <-asked:
		return out()
	case err := <-broken:
		return err
	}
}

func inTailnet(a netip.Addr) bool { return netip.MustParsePrefix("100.64.0.0/10").Contains(a) }

var errSignedOut = fmt.Errorf("signed out")

// up waits until the network runs, and passes on the page to sign in at.
func up(ctx context.Context, s *tsnet.Server, login bool, say func(string, ...any)) error {
	lc, err := s.LocalClient()
	if err != nil {
		return err
	}
	w, err := lc.WatchIPNBus(ctx, ipn.NotifyInitialState)
	if err != nil {
		return err
	}
	defer w.Close()
	told, asked := "", false
	var since time.Time
	var gone atomic.Bool
	tell := func(url string) {
		if login && url != "" && url != told {
			told = url
			say("url %s", url)
		}
	}
	for {
		n, err := w.Next()
		if gone.Load() {
			return errSignedOut
		}
		if err != nil {
			return err
		}
		if n.ErrMessage != nil {
			return fmt.Errorf("%s", *n.ErrMessage)
		}
		if n.BrowseToURL != nil {
			tell(*n.BrowseToURL)
		}
		if n.State == nil {
			continue
		}
		switch *n.State {
		case ipn.NeedsLogin:
			if !login {
				// one that has signed in passes through this for a moment as it starts: only a lasting one counts
				if since.IsZero() {
					since = time.Now()
					go func() {
						time.Sleep(6 * time.Second)
						if st, err := lc.StatusWithoutPeers(ctx); err == nil && st.BackendState == "NeedsLogin" {
							gone.Store(true)
							w.Close()
						}
					}()
				}
				continue
			}
			if st, err := lc.StatusWithoutPeers(ctx); err == nil && st.AuthURL != "" {
				tell(st.AuthURL)
			} else if !asked {
				asked = true
				lc.StartLoginInteractive(ctx)
			}
		case ipn.Running:
			return nil
		}
	}
}

func main() {
	dir := flag.String("dir", "", "where this computer's identity is kept")
	name := flag.String("name", "", "a name for it")
	login := flag.Bool("login", false, "sign in if needed")
	flag.Parse()
	if *dir == "" {
		fmt.Println("error no folder")
		os.Exit(2)
	}
	os.Setenv("TS_NO_LOGS_NO_SUPPORT", "true") // nothing goes to Tailscale's log service
	if os.Getenv("MKDNET_CONTROL") != "" {
		netns.SetEnabled(false) // a made-up network on this computer, for tests
	}
	err := run(options{dir: *dir, name: *name, control: os.Getenv("MKDNET_CONTROL"), login: *login, in: os.Stdin, out: os.Stdout, logf: func(f string, a ...any) {
		if os.Getenv("MKDNET_DEBUG") != "" {
			fmt.Fprintf(os.Stderr, f+"\n", a...)
		}
	}})
	if err != nil {
		fmt.Println("error", strings.ReplaceAll(err.Error(), "\n", " "))
		os.Exit(1)
	}
}
