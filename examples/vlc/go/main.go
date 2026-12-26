// main.go: play a file without a window with libvlc-go (cgo).
//
//	go run . FILE
package main

import (
	"fmt"
	"log"
	"os"
	"time"

	vlc "github.com/adrg/libvlc-go/v3"
)

func check(err error) {
	if err != nil {
		log.Fatal(err)
	}
}

func main() {
	if len(os.Args) != 2 {
		log.Fatal("usage: vlc FILE")
	}
	// BOOK:main
	check(vlc.Init("--quiet", "--vout=vdummy", "--aout=adummy"))
	defer vlc.Release()

	player, err := vlc.NewPlayer()
	check(err)
	defer func() { player.Stop(); player.Release() }()

	media, err := player.LoadMediaFromPath(os.Args[1])
	check(err)
	defer media.Release()

	manager, err := player.EventManager()
	check(err)
	// The callback runs in a LibVLC thread: send to a buffered channel, never block.
	events := make(chan vlc.Event, 16)
	var ids []vlc.EventID
	for _, e := range []vlc.Event{vlc.MediaPlayerPlaying, vlc.MediaPlayerEndReached,
		vlc.MediaPlayerEncounteredError} {
		id, err := manager.Attach(e, func(ev vlc.Event, _ interface{}) {
			select {
			case events <- ev:
			default:
			}
		}, nil)
		check(err)
		ids = append(ids, id)
	}
	defer manager.Detach(ids...)

	check(player.Play())
	for {
		select {
		case ev := <-events:
			switch ev {
			case vlc.MediaPlayerPlaying:
				n, _ := player.MediaLength()
				fmt.Printf("playing, %d ms\n", n)
			case vlc.MediaPlayerEndReached:
				st, err := media.Stats()
				check(err)
				fmt.Printf("end: decoded %d, displayed %d, lost %d\n", st.DecodedVideo,
					st.DisplayedPictures, st.LostPictures)
				return
			default:
				log.Print("playback error")
				return
			}
		case <-time.After(30 * time.Second):
			log.Print("timeout")
			return
		}
	}
	// BOOK:end
}
