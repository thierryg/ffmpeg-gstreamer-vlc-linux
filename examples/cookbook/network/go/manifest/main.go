// manifest: read an HLS or DASH manifest, choose a rendition, download the latest segments.
//
//	manifest URL KBPS COUNT OUT
package main

import (
	"bytes"
	"encoding/xml"
	"fmt"
	"io"
	"log"
	"net/http"
	"net/url"
	"os"
	"regexp"
	"strconv"
	"strings"
	"time"
)

var client = http.Client{Timeout: 10 * time.Second} // http.DefaultClient waits for ever

func get(u string) ([]byte, error) {
	r, err := client.Get(u)
	if err != nil {
		return nil, err
	}
	defer r.Body.Close()
	if r.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("%s: %s", u, r.Status)
	}
	return io.ReadAll(r.Body)
}

func join(base, ref string) string {
	b, err := url.Parse(base)
	if err != nil {
		return ref
	}
	r, err := b.Parse(ref)
	if err != nil {
		return ref
	}
	return r.String()
}

// choose returns the index of the best rate below 80 % of the throughput, or of the smallest.
func choose(rates []int, kbps int) int {
	best := 0
	for i, r := range rates {
		fits, now := r <= kbps*800, rates[best] <= kbps*800
		if (fits && (!now || r > rates[best])) || (!fits && !now && r < rates[best]) {
			best = i
		}
	}
	return best
}

// BOOK:parse
// Only the fields that the program needs: encoding/xml ignores the others.
type template struct {
	Media    string `xml:"media,attr"`
	Init     string `xml:"initialization,attr"`
	Start    *int   `xml:"startNumber,attr"` // pointer: "absent" is different from 0
	Segments []struct {
		Repeat int `xml:"r,attr"`
	} `xml:"SegmentTimeline>S"`
}
type mpd struct {
	Sets []struct {
		Type     string    `xml:"contentType,attr"`
		Template *template `xml:"SegmentTemplate"`
		Reps     []struct {
			ID       string    `xml:"id,attr"`
			Rate     int       `xml:"bandwidth,attr"`
			Width    int       `xml:"width,attr"`
			Template *template `xml:"SegmentTemplate"`
		} `xml:"Representation"`
	} `xml:"Period>AdaptationSet"`
}

// BOOK:end

var number = regexp.MustCompile(`\$Number(?:%0(\d+)d)?\$`)

func dash(base string, text []byte, kbps int) (rate int, init, media []string, err error) {
	var m mpd
	if err = xml.Unmarshal(text, &m); err != nil {
		return
	}
	for _, s := range m.Sets {
		if len(s.Reps) == 0 || (s.Type != "video" && s.Reps[0].Width == 0) {
			continue
		}
		rates := make([]int, len(s.Reps))
		for i, r := range s.Reps {
			rates[i] = r.Rate
		}
		r := s.Reps[choose(rates, kbps)]
		t, n := r.Template, 1
		if t == nil {
			t = s.Template // inherited
		}
		if t.Start != nil {
			n = *t.Start
		}
		name := func(p string, n int) string {
			p = strings.ReplaceAll(p, "$RepresentationID$", r.ID)
			return join(base, number.ReplaceAllStringFunc(p, func(x string) string {
				w, _ := strconv.Atoi(number.FindStringSubmatch(x)[1])
				return fmt.Sprintf("%0*d", w, n)
			}))
		}
		for _, s := range t.Segments {
			for range s.Repeat + 1 {
				media = append(media, name(t.Media, n))
				n++
			}
		}
		return r.Rate, []string{name(t.Init, 0)}, media, nil
	}
	return 0, nil, nil, fmt.Errorf("no video in the manifest")
}

var (
	variant = regexp.MustCompile(`#EXT-X-STREAM-INF:(?:.*,)?BANDWIDTH=(\d+).*\n([^#\s].*)`)
	mapURI  = regexp.MustCompile(`#EXT-X-MAP:URI="([^"]+)"`)
)

func hls(base string, text []byte, kbps int) (rate int, init, media []string, err error) {
	if v := variant.FindAllSubmatch(text, -1); v != nil {
		rates := make([]int, len(v))
		for i := range v {
			rates[i], _ = strconv.Atoi(string(v[i][1]))
		}
		i := choose(rates, kbps)
		rate, base = rates[i], join(base, strings.TrimSpace(string(v[i][2])))
		if text, err = get(base); err != nil {
			return
		}
	}
	for _, m := range mapURI.FindAllSubmatch(text, -1) {
		init = append(init, join(base, string(m[1])))
	}
	for l := range strings.Lines(string(text)) {
		if l = strings.TrimSpace(l); l != "" && l[0] != '#' {
			media = append(media, join(base, l))
		}
	}
	return
}

func run(u string, kbps, count int, out string) error {
	text, err := get(u)
	if err != nil {
		return err
	}
	parse := dash
	if bytes.HasPrefix(text, []byte("#EXTM3U")) {
		parse = hls
	}
	rate, init, media, err := parse(u, text, kbps)
	if err != nil {
		return err
	}
	chosen := media[max(0, len(media)-count):]
	var data []byte
	for _, s := range append(init, chosen...) {
		b, err := get(s)
		if err != nil {
			return err
		}
		data = append(data, b...)
	}
	fmt.Printf("rendition %d bit/s, %d of %d segments, %d bytes\n",
		rate, len(chosen), len(media), len(data))
	return os.WriteFile(out, data, 0o644)
}

func main() {
	if len(os.Args) != 5 {
		log.Fatal("usage: manifest URL KBPS COUNT OUT")
	}
	kbps, _ := strconv.Atoi(os.Args[2])
	count, _ := strconv.Atoi(os.Args[3])
	if err := run(os.Args[1], kbps, count, os.Args[4]); err != nil {
		log.Fatal(err)
	}
}
