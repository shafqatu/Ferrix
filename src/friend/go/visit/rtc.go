// SPDX-License-Identifier: GPL-3.0-or-later
package visit

import (
	"encoding/json"
	"errors"
	"net"
	"strings"
	"time"

	"github.com/pion/interceptor"
	"github.com/pion/webrtc/v3"
)

const channelName = "ferrix-help"

var errBlocked = errors.New("no way through")

// Where the engine may be reached, and what it asks
type engineSetup struct {
	port     int    // UDP port for the same network (0: any)
	finder   string // host:port of a STUN server ("": only addresses this computer knows itself)
	loopback bool   // tests
	extra    string // tests: one more address to offer, ip:port
}

// newPeer makes one side of the connection: VP8 one way, one data channel.
func newPeer(s engineSetup) (*webrtc.PeerConnection, func(), error) {
	media := &webrtc.MediaEngine{}
	feedback := []webrtc.RTCPFeedback{{Type: "nack"}, {Type: "nack", Parameter: "pli"}, {Type: "ccm", Parameter: "fir"}}
	if err := media.RegisterCodec(webrtc.RTPCodecParameters{
		RTPCodecCapability: webrtc.RTPCodecCapability{MimeType: webrtc.MimeTypeVP8, ClockRate: 90000, RTCPFeedback: feedback}, PayloadType: 96,
	}, webrtc.RTPCodecTypeVideo); err != nil {
		return nil, nil, err
	}
	registry := &interceptor.Registry{}
	if err := webrtc.ConfigureNack(media, registry); err != nil {
		return nil, nil, err
	}
	if err := webrtc.ConfigureRTCPReports(registry); err != nil {
		return nil, nil, err
	}
	var set webrtc.SettingEngine
	set.SetICETimeouts(6*time.Second, 20*time.Second, 2*time.Second)
	set.SetIncludeLoopbackCandidate(s.loopback)
	set.SetReceiveMTU(1600)
	closeMux := func() {}
	if s.port > 0 {
		// One port for the same network, which the firewall knows (securityd)
		conn, err := net.ListenUDP("udp", &net.UDPAddr{Port: s.port})
		if err == nil {
			mux := webrtc.NewICEUDPMux(nil, conn)
			set.SetICEUDPMux(mux)
			closeMux = func() { _ = mux.Close(); _ = conn.Close() }
		}
	}
	api := webrtc.NewAPI(webrtc.WithMediaEngine(media), webrtc.WithInterceptorRegistry(registry), webrtc.WithSettingEngine(set))
	var conf webrtc.Configuration
	if s.finder != "" {
		conf.ICEServers = []webrtc.ICEServer{{URLs: []string{"stun:" + s.finder}}}
	}
	pc, err := api.NewPeerConnection(conf)
	if err != nil {
		closeMux()
		return nil, nil, err
	}
	return pc, closeMux, nil
}

// Finder: is this a STUN server's address, host:port?
func Finder(s string) bool {
	if s == "" {
		return true
	}
	host, port, err := net.SplitHostPort(s)
	return err == nil && host != "" && port != "" && len(s) <= 200 && !strings.ContainsAny(s, "/?#@ ")
}

// The connection's details, as they go into a sealed note
type details struct {
	SDP string `json:"sdp"`
}

// described gives this side's details with every address found. The search for
// addresses gets a few seconds; what it found by then goes.
func described(pc *webrtc.PeerConnection, desc webrtc.SessionDescription, extra string) ([]byte, error) {
	gathered := webrtc.GatheringCompletePromise(pc)
	if err := pc.SetLocalDescription(desc); err != nil {
		return nil, err
	}
	select {
	case <-gathered:
	case <-time.After(5 * time.Second):
	}
	local := pc.LocalDescription()
	if local == nil {
		return nil, errBlocked
	}
	sdp := local.SDP
	if host, port, err := net.SplitHostPort(extra); extra != "" && err == nil {
		sdp = strings.ReplaceAll(sdp, "a=end-of-candidates\r\n", "")
		sdp = strings.TrimRight(sdp, "\r\n") + "\r\n"
		// (to the first part: everything goes over one connection)
		line := "a=candidate:9999 1 udp 2130706431 " + host + " " + port + " typ host\r\n"
		if i := strings.Index(sdp, "\r\nm="); i >= 0 {
			if j := strings.Index(sdp[i+4:], "\r\nm="); j >= 0 {
				k := i + 4 + j + 2
				sdp = sdp[:k] + line + sdp[k:]
			} else {
				sdp += line
			}
		}
	}
	return json.Marshal(details{SDP: sdp})
}

func readDetails(raw []byte, kind webrtc.SDPType) (d webrtc.SessionDescription, err error) {
	var in details
	if len(raw) > 16*1024 || json.Unmarshal(raw, &in) != nil || in.SDP == "" {
		return d, errBlocked
	}
	return webrtc.SessionDescription{Type: kind, SDP: in.SDP}, nil
}

// A stranger's words go into pion's parsers: whatever they do there, it stays
// an error of this visit
func guarded(f func() error) (err error) {
	defer func() {
		if recover() != nil {
			err = errBlocked
		}
	}()
	return f()
}
