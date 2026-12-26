// llorigin: a small Low-Latency HLS origin. It reads fragmented MP4 (one fragment per frame) on
// the standard input, groups the fragments into parts and segments, and serves the playlist with
// blocking reload and preload hints. Memory only, one rendition: a program to learn from.
//
//	ffmpeg ... -movflags +frag_every_frame+empty_moov+default_base_moof -f mp4 - |
//	    llorigin -addr :8080 -part 0.2 -segment 2 -fps 30
package main

import (
	"bufio"
	"bytes"
	"encoding/binary"
	"flag"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"strconv"
	"strings"
	"sync"
	"time"
)

type part struct {
	data []byte
	dur  float64
	key  bool
}
type segment struct {
	parts []part
	start time.Time
	done  bool
}

// BOOK:state
// stream holds the window. Readers wait on "changed", which is closed and replaced at each part.
type stream struct {
	mu      sync.Mutex
	init    []byte
	segs    []*segment
	first   int // media sequence number of segs[0]
	changed chan struct{}
	target  float64 // part target
	segDur  float64
	ended   bool
}

func (s *stream) broadcast() { close(s.changed); s.changed = make(chan struct{}) }

// find returns part p of segment n (p = -1: the complete segment), or a channel to wait on.
func (s *stream) find(n, p int) ([]byte, bool, <-chan struct{}) {
	s.mu.Lock()
	defer s.mu.Unlock()
	i := n - s.first
	if i < 0 {
		return nil, false, nil // out of the window
	}
	if i < len(s.segs) {
		g := s.segs[i]
		switch {
		case p >= 0 && p < len(g.parts):
			return g.parts[p].data, true, nil
		case p >= 0 && g.done:
			return nil, false, nil
		case p < 0 && g.done:
			var b bytes.Buffer
			for _, x := range g.parts {
				b.Write(x.data)
			}
			return b.Bytes(), true, nil
		}
	} else if i > len(s.segs)+1 || s.ended {
		return nil, false, nil
	}
	return nil, false, s.changed
}

// BOOK:end

// BOOK:playlist
func (s *stream) playlist() string {
	s.mu.Lock()
	defer s.mu.Unlock()
	var b strings.Builder
	fmt.Fprintf(&b, "#EXTM3U\n#EXT-X-VERSION:9\n#EXT-X-TARGETDURATION:%d\n", int(s.segDur+.5))
	fmt.Fprintf(&b, "#EXT-X-SERVER-CONTROL:CAN-BLOCK-RELOAD=YES,PART-HOLD-BACK=%.3f\n", 3*s.target)
	fmt.Fprintf(&b, "#EXT-X-PART-INF:PART-TARGET=%.3f\n", s.target)
	fmt.Fprintf(&b, "#EXT-X-MEDIA-SEQUENCE:%d\n#EXT-X-MAP:URI=\"init.mp4\"\n", s.first)
	for i, g := range s.segs {
		n := s.first + i
		fmt.Fprintf(&b, "#EXT-X-PROGRAM-DATE-TIME:%s\n",
			g.start.UTC().Format("2006-01-02T15:04:05.000Z"))
		if i >= len(s.segs)-3 { // parts are listed only near the live edge
			for j, p := range g.parts {
				ind := ""
				if p.key {
					ind = ",INDEPENDENT=YES"
				}
				fmt.Fprintf(&b, "#EXT-X-PART:DURATION=%.5f,URI=\"part%d.%d.mp4\"%s\n", p.dur, n, j, ind)
			}
		}
		if g.done {
			d := 0.
			for _, p := range g.parts {
				d += p.dur
			}
			fmt.Fprintf(&b, "#EXTINF:%.5f,\nseg%d.mp4\n", d, n)
		}
	}
	if s.ended {
		b.WriteString("#EXT-X-ENDLIST\n")
	} else if n := len(s.segs); n > 0 {
		sn, pn := s.first+n-1, len(s.segs[n-1].parts)
		if s.segs[n-1].done {
			sn, pn = sn+1, 0
		}
		fmt.Fprintf(&b, "#EXT-X-PRELOAD-HINT:TYPE=PART,URI=\"part%d.%d.mp4\"\n", sn, pn)
	}
	return b.String()
}

// BOOK:end

// BOOK:serve
func (s *stream) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	name := strings.TrimPrefix(r.URL.Path, "/")
	h := w.Header()
	h.Set("Access-Control-Allow-Origin", "*") // players run in pages of another origin
	n, p := -1, -1
	switch {
	case name == "live.m3u8":
		h.Set("Content-Type", "application/vnd.apple.mpegurl")
		h.Set("Cache-Control", "max-age=1")
		if q := r.URL.Query(); q.Has("_HLS_msn") { // blocking reload: answer when the part exists
			n, _ = strconv.Atoi(q.Get("_HLS_msn"))
			p, _ = strconv.Atoi(q.Get("_HLS_part"))
			if !q.Has("_HLS_part") {
				p = -1
			}
			if _, _, err := s.wait(r, n, p); err != nil {
				http.Error(w, err.Error(), http.StatusServiceUnavailable)
				return
			}
			h.Set("Cache-Control", "max-age=6") // the URL is unique: a CDN can share the answer
		}
		io.WriteString(w, s.playlist())
		return
	case name == "init.mp4":
		h.Set("Content-Type", "video/mp4")
		w.Write(s.init)
		return
	case strings.HasPrefix(name, "seg"):
		fmt.Sscanf(name, "seg%d.mp4", &n)
	case strings.HasPrefix(name, "part"):
		fmt.Sscanf(name, "part%d.%d.mp4", &n, &p)
	}
	data, ok, err := s.wait(r, n, p) // the hinted part is requested before it exists
	if !ok || err != nil {
		http.NotFound(w, r)
		return
	}
	h.Set("Content-Type", "video/mp4")
	h.Set("Cache-Control", "max-age=3600, immutable")
	w.Write(data)
}

func (s *stream) wait(r *http.Request, n, p int) ([]byte, bool, error) {
	timeout := time.After(3 * time.Duration(s.segDur*float64(time.Second)))
	for {
		data, ok, ch := s.find(n, p)
		if ch == nil {
			return data, ok, nil
		}
		select {
		case <-ch:
		case <-r.Context().Done():
			return nil, false, r.Context().Err()
		case <-timeout:
			return nil, false, fmt.Errorf("segment %d part %d is not available", n, p)
		}
	}
}

// BOOK:end

func box(r io.Reader) (string, []byte, error) {
	h := make([]byte, 8)
	if _, err := io.ReadFull(r, h); err != nil {
		return "", nil, err
	}
	n := binary.BigEndian.Uint32(h)
	if n < 8 || n > 64<<20 {
		return "", nil, fmt.Errorf("box of %d bytes", n)
	}
	b := make([]byte, n)
	copy(b, h)
	_, err := io.ReadFull(r, b[8:])
	return string(h[4:]), b, err
}

// isKey looks for a sample flagged as "does not depend on others" in the trun or tfhd box.
func isKey(moof []byte) bool {
	if i := bytes.Index(moof, []byte("trun")); i > 0 {
		f := binary.BigEndian.Uint32(moof[i+4:]) & 0xffffff
		if f&4 != 0 { // first_sample_flags
			o := i + 12
			if f&1 != 0 {
				o += 4
			}
			return binary.BigEndian.Uint32(moof[o:])>>24&3 == 2
		}
	}
	if i := bytes.Index(moof, []byte("tfhd")); i > 0 { // default sample flags are the last field
		f := binary.BigEndian.Uint32(moof[i+4:]) & 0xffffff
		if f&0x20 != 0 {
			n := int(binary.BigEndian.Uint32(moof[i-4:]))
			return binary.BigEndian.Uint32(moof[i-4+n-4:])>>24&3 == 2
		}
	}
	return false
}

func (s *stream) ingest(r io.Reader, fps float64) error {
	var moof []byte
	var cur part
	flush := func(closing bool) {
		s.mu.Lock()
		if len(cur.data) > 0 {
			g := s.segs[len(s.segs)-1]
			g.parts = append(g.parts, cur)
			cur = part{}
		}
		if closing && len(s.segs) > 0 {
			s.segs[len(s.segs)-1].done = true
		}
		s.broadcast()
		s.mu.Unlock()
	}
	seg := 0.
	for {
		t, b, err := box(r)
		if err != nil {
			flush(true)
			s.mu.Lock()
			s.ended = true
			s.broadcast()
			s.mu.Unlock()
			return err
		}
		switch t {
		case "ftyp", "moov":
			s.init = append(s.init, b...)
		case "moof":
			moof = b
		case "mdat":
			key := isKey(moof)
			if len(s.segs) == 0 || key && seg > s.segDur-.5/fps {
				if len(s.segs) > 0 {
					flush(true)
				}
				s.mu.Lock()
				s.segs = append(s.segs, &segment{start: time.Now()})
				if len(s.segs) > 8 {
					s.segs = s.segs[1:]
					s.first++
				}
				s.mu.Unlock()
				seg = 0
			}
			if len(cur.data) == 0 {
				cur.key = key
			}
			cur.data = append(append(cur.data, moof...), b...)
			cur.dur += 1 / fps
			seg += 1 / fps
			if cur.dur > s.target-.5/fps {
				flush(false)
			}
		}
	}
}

func main() {
	addr := flag.String("addr", "127.0.0.1:8080", "listen address")
	target := flag.Float64("part", .2, "part duration in seconds")
	seg := flag.Float64("segment", 2, "segment duration in seconds")
	fps := flag.Float64("fps", 30, "frame rate of the input")
	flag.Parse()
	s := &stream{changed: make(chan struct{}), target: *target, segDur: *seg}
	go func() { log.Fatal(http.ListenAndServe(*addr, s)) }()
	if err := s.ingest(bufio.NewReaderSize(os.Stdin, 1<<20), *fps); err != io.EOF {
		log.Fatal(err)
	}
	time.Sleep(3 * time.Second) // let the players read the end
}
