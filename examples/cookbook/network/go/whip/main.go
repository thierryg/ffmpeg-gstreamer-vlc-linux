// whip: forward an RTP stream (Opus, UDP) to a WHIP server, with Pion.
//
//	whip RTP_PORT URL [TOKEN]
package main

import (
	"bytes"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"syscall"

	"github.com/pion/webrtc/v4"
)

func publish(endpoint, token string) (*webrtc.TrackLocalStaticRTP, func(), error) {
	var s webrtc.SettingEngine
	s.SetIncludeLoopbackCandidate(true) // for the local tests
	api := webrtc.NewAPI(webrtc.WithSettingEngine(s))
	pc, err := api.NewPeerConnection(webrtc.Configuration{}) // no STUN server
	if err != nil {
		return nil, nil, err
	}
	track, err := webrtc.NewTrackLocalStaticRTP(webrtc.RTPCodecCapability{
		MimeType: webrtc.MimeTypeOpus, ClockRate: 48000, Channels: 2}, "audio", "cookbook")
	if err != nil {
		return nil, nil, err
	}
	// BOOK:whip
	if _, err = pc.AddTransceiverFromTrack(track, webrtc.RTPTransceiverInit{
		Direction: webrtc.RTPTransceiverDirectionSendonly}); err != nil {
		return nil, nil, err
	}
	pc.OnConnectionStateChange(func(s webrtc.PeerConnectionState) { log.Println("connection:", s) })
	offer, err := pc.CreateOffer(nil)
	if err != nil {
		return nil, nil, err
	}
	done := webrtc.GatheringCompletePromise(pc)
	if err = pc.SetLocalDescription(offer); err != nil {
		return nil, nil, err
	}
	<-done
	answer, resource, err := post(endpoint, token, pc.LocalDescription().SDP)
	if err != nil {
		return nil, nil, err
	}
	leave := func() { // the end of the session is an HTTP DELETE on the resource
		if r, err := http.NewRequest(http.MethodDelete, resource, nil); err == nil {
			_, _ = http.DefaultClient.Do(r)
		}
		_ = pc.Close()
	}
	return track, leave, pc.SetRemoteDescription(webrtc.SessionDescription{
		Type: webrtc.SDPTypeAnswer, SDP: answer})
}

// BOOK:end

func post(endpoint, token, sdp string) (answer, resource string, err error) {
	r, err := http.NewRequest(http.MethodPost, endpoint, bytes.NewBufferString(sdp))
	if err != nil {
		return
	}
	r.Header.Set("Content-Type", "application/sdp")
	if token != "" {
		r.Header.Set("Authorization", "Bearer "+token)
	}
	a, err := http.DefaultClient.Do(r)
	if err != nil {
		return
	}
	defer a.Body.Close()
	b, err := io.ReadAll(a.Body)
	if a.StatusCode != http.StatusCreated {
		return "", "", fmt.Errorf("WHIP: %s: %s", a.Status, b)
	}
	base, _ := url.Parse(endpoint)
	if u, e := base.Parse(a.Header.Get("Location")); e == nil {
		resource = u.String()
	}
	return string(b), resource, err
}

func main() {
	if len(os.Args) < 3 {
		log.Fatal("usage: whip RTP_PORT URL [TOKEN]")
	}
	in, err := net.ListenPacket("udp4", "127.0.0.1:"+os.Args[1])
	if err != nil {
		log.Fatal(err)
	}
	track, leave, err := publish(os.Args[2], append(os.Args, "")[3])
	if err != nil {
		log.Fatal(err)
	}
	stop := make(chan os.Signal, 1)
	signal.Notify(stop, os.Interrupt, syscall.SIGTERM)
	go func() { <-stop; _ = in.Close() }()
	b := make([]byte, 1500)
	for {
		n, _, err := in.ReadFrom(b)
		if err != nil {
			break
		}
		_, _ = track.Write(b[:n]) // payload type and SSRC are rewritten by Pion
	}
	leave()
}
