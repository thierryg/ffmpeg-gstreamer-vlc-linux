// A minimal selective forwarding unit with Pion: one publisher, N subscribers, no transcoding.
// Everything runs in one process so that it can be tested without a browser.
//
//	go run . -subscribers 3 -seconds 4
package main

import (
	"flag"
	"fmt"
	"log"
	"os"
	"sync/atomic"
	"time"

	"github.com/pion/rtcp"
	"github.com/pion/webrtc/v4"
	"github.com/pion/webrtc/v4/pkg/media"
)

func must[T any](v T, err error) T {
	if err != nil {
		log.Fatal(err)
	}
	return v
}

// signal connects two peers directly: in production the descriptions travel over HTTP (WHIP, WHEP)
func signal(offerer, answerer *webrtc.PeerConnection) {
	offer := must(offerer.CreateOffer(nil))
	done := webrtc.GatheringCompletePromise(offerer)
	if err := offerer.SetLocalDescription(offer); err != nil {
		log.Fatal(err)
	}
	<-done
	if err := answerer.SetRemoteDescription(*offerer.LocalDescription()); err != nil {
		log.Fatal(err)
	}
	answer := must(answerer.CreateAnswer(nil))
	done = webrtc.GatheringCompletePromise(answerer)
	if err := answerer.SetLocalDescription(answer); err != nil {
		log.Fatal(err)
	}
	<-done
	if err := offerer.SetRemoteDescription(*answerer.LocalDescription()); err != nil {
		log.Fatal(err)
	}
}

func main() {
	n := flag.Int("subscribers", 3, "number of receivers")
	secs := flag.Int("seconds", 4, "duration")
	flag.Parse()
	opus := webrtc.RTPCodecCapability{MimeType: webrtc.MimeTypeOpus, ClockRate: 48000, Channels: 2}

	// BOOK:forward
	// One outgoing track, shared by all the subscribers: WriteRTP copies the packet to each
	// of them and rewrites the SSRC and the payload type. The media is never decoded.
	shared := must(webrtc.NewTrackLocalStaticRTP(opus, "audio", "room"))
	var in, plis atomic.Int64
	ingest := must(webrtc.NewPeerConnection(webrtc.Configuration{}))
	ingest.OnTrack(func(t *webrtc.TrackRemote, r *webrtc.RTPReceiver) {
		for {
			pkt, _, err := t.ReadRTP()
			if err != nil {
				return
			}
			in.Add(1)
			if err := shared.WriteRTP(pkt); err != nil {
				return
			}
		}
	})
	// BOOK:end

	out := make([]atomic.Int64, *n)
	var subs []*webrtc.PeerConnection
	for i := range *n {
		egress := must(webrtc.NewPeerConnection(webrtc.Configuration{}))
		client := must(webrtc.NewPeerConnection(webrtc.Configuration{}))
		sender := must(egress.AddTrack(shared))
		// BOOK:feedback
		go func() { // RTCP of a subscriber: NACK is answered by Pion, PLI must go to the publisher
			for {
				pkts, _, err := sender.ReadRTCP()
				if err != nil {
					return
				}
				for _, p := range pkts {
					if _, ok := p.(*rtcp.PictureLossIndication); ok {
						plis.Add(1) // a video SFU limits the rate, then: ingest.WriteRTCP(PLI)
					}
				}
			}
		}()
		// BOOK:end
		client.OnTrack(func(t *webrtc.TrackRemote, _ *webrtc.RTPReceiver) {
			for {
				if _, _, err := t.ReadRTP(); err != nil {
					return
				}
				out[i].Add(1)
			}
		})
		signal(egress, client)
		subs = append(subs, egress, client)
	}

	publisher := must(webrtc.NewPeerConnection(webrtc.Configuration{}))
	mic := must(webrtc.NewTrackLocalStaticSample(opus, "audio", "mic"))
	must(publisher.AddTrack(mic))
	connected := make(chan struct{})
	publisher.OnConnectionStateChange(func(s webrtc.PeerConnectionState) {
		fmt.Println("publisher:", s)
		if s == webrtc.PeerConnectionStateConnected {
			close(connected)
		}
	})
	signal(publisher, ingest)
	<-connected

	sent := 0
	tick := time.NewTicker(20 * time.Millisecond)
	for end := time.Now().Add(time.Duration(*secs) * time.Second); time.Now().Before(end); sent++ {
		<-tick.C // 0xf8 0xff 0xfe is a valid Opus packet: 20 ms of silence
		_ = mic.WriteSample(media.Sample{Data: []byte{0xf8, 0xff, 0xfe}, Duration: 20 * time.Millisecond})
	}
	time.Sleep(100 * time.Millisecond)

	fmt.Printf("published %d packets, SFU received %d\n", sent, in.Load())
	ok := in.Load() > int64(sent)*9/10
	for i := range out {
		fmt.Printf("subscriber %d received %d\n", i+1, out[i].Load())
		ok = ok && out[i].Load() > int64(sent)*9/10
	}
	for _, p := range append(subs, publisher, ingest) {
		_ = p.Close()
	}
	if !ok {
		os.Exit(1)
	}
}
