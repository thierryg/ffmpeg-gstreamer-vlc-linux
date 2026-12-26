// whipd: a WHIP server for the tests. It accepts one Opus publisher, counts the
// packets, and writes an Ogg file.
//
//	whipd ADDRESS SECONDS OUT.ogg      stops SECONDS after the first media packet
package main

import (
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"strconv"
	"time"

	"github.com/pion/webrtc/v4"
	"github.com/pion/webrtc/v4/pkg/media/oggwriter"
)

// BOOK:server
func whip(pc *webrtc.PeerConnection) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		if r.Method == http.MethodDelete { // the publisher leaves
			_ = pc.Close()
			return
		}
		offer, err := io.ReadAll(io.LimitReader(r.Body, 1<<16))
		if err != nil || r.Header.Get("Content-Type") != "application/sdp" {
			http.Error(w, "an SDP offer is required", http.StatusUnsupportedMediaType)
			return
		}
		done := webrtc.GatheringCompletePromise(pc) // all candidates in the answer: no trickle
		if err = pc.SetRemoteDescription(webrtc.SessionDescription{
			Type: webrtc.SDPTypeOffer, SDP: string(offer)}); err == nil {
			var answer webrtc.SessionDescription
			if answer, err = pc.CreateAnswer(nil); err == nil {
				err = pc.SetLocalDescription(answer)
			}
		}
		if err != nil {
			http.Error(w, err.Error(), http.StatusBadRequest)
			return
		}
		<-done
		w.Header().Set("Content-Type", "application/sdp")
		w.Header().Set("Location", "/whip/1") // the resource to DELETE
		w.WriteHeader(http.StatusCreated)
		_, _ = io.WriteString(w, pc.LocalDescription().SDP)
	}
}

// BOOK:end

func main() {
	secs, _ := strconv.Atoi(os.Args[2])
	var s webrtc.SettingEngine
	s.SetIncludeLoopbackCandidate(true) // the test has no other network
	pc, err := webrtc.NewAPI(webrtc.WithSettingEngine(s)).NewPeerConnection(webrtc.Configuration{})
	if err != nil {
		log.Fatal(err)
	}
	finished := make(chan string, 1)
	pc.OnTrack(func(t *webrtc.TrackRemote, _ *webrtc.RTPReceiver) {
		out, err := oggwriter.New(os.Args[3], 48000, 2)
		if err != nil {
			log.Fatal(err)
		}
		var first, last uint16
		n, bytes := 0, 0
		for end := time.Now().Add(time.Duration(secs) * time.Second); time.Now().Before(end); {
			p, _, err := t.ReadRTP()
			if err != nil {
				break
			}
			if n++; n == 1 {
				first = p.SequenceNumber
			}
			last, bytes = p.SequenceNumber, bytes+len(p.Payload)
			_ = out.WriteRTP(p)
		}
		_ = out.Close()
		finished <- fmt.Sprintf("%s: %d packets, lost %d, %d kbit/s",
			t.Codec().MimeType, n, int(last-first)+1-n, bytes*8/secs/1000)
	})
	http.HandleFunc("/whip", whip(pc))
	http.HandleFunc("/whip/1", whip(pc))
	go func() { log.Fatal(http.ListenAndServe(os.Args[1], nil)) }()
	select {
	case s := <-finished:
		fmt.Println(s)
	case <-time.After(time.Duration(secs+40) * time.Second):
		log.Fatal("no media received")
	}
}
