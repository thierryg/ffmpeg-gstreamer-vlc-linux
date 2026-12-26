// audio: the PCM devices of ALSA through cgo. One JSON line for each direction.
// go build -o audio audio.go
package main

/*
#cgo LDFLAGS: -lasound
#include <alsa/asoundlib.h>
*/
import "C"

import (
	"encoding/json"
	"fmt"
	"os"
	"unsafe"
)

type pcm struct {
	PCM       string    `json:"pcm"`
	Card      string    `json:"card"`
	Direction string    `json:"direction"`
	Channels  [2]C.uint `json:"channels"`
	Rates     [2]C.uint `json:"rates"`
	Formats   []string  `json:"formats"`
}

// BOOK:audio
func describe(card string, c, d C.int, dir C.snd_pcm_stream_t) (r pcm, ok bool) {
	r = pcm{PCM: fmt.Sprintf("hw:%d,%d", c, d), Card: card,
		Direction: C.GoString(C.snd_pcm_stream_name(dir))}
	name := C.CString(r.PCM) // memory of C: the garbage collector does not see it
	defer C.free(unsafe.Pointer(name))
	var h *C.snd_pcm_t
	if C.snd_pcm_open(&h, name, dir, C.SND_PCM_NONBLOCK) < 0 {
		return r, false
	}
	defer C.snd_pcm_close(h)
	var p *C.snd_pcm_hw_params_t
	C.snd_pcm_hw_params_malloc(&p) // the "alloca" macros do not work with cgo
	defer C.snd_pcm_hw_params_free(p)
	C.snd_pcm_hw_params_any(h, p)
	var sub C.int
	C.snd_pcm_hw_params_get_channels_min(p, &r.Channels[0])
	C.snd_pcm_hw_params_get_channels_max(p, &r.Channels[1])
	C.snd_pcm_hw_params_get_rate_min(p, &r.Rates[0], &sub)
	C.snd_pcm_hw_params_get_rate_max(p, &r.Rates[1], &sub)
	for f := C.snd_pcm_format_t(0); f <= C.SND_PCM_FORMAT_LAST; f++ {
		if C.snd_pcm_hw_params_test_format(h, p, f) == 0 {
			r.Formats = append(r.Formats, C.GoString(C.snd_pcm_format_name(f)))
		}
	}
	return r, true
}

// BOOK:end

func main() {
	out := json.NewEncoder(os.Stdout)
	for c := C.int(-1); C.snd_card_next(&c) == 0 && c >= 0; {
		var card *C.char
		var h *C.snd_ctl_t
		ctl := C.CString(fmt.Sprintf("hw:%d", c))
		if C.snd_card_get_name(c, &card) == 0 && C.snd_ctl_open(&h, ctl, 0) == 0 {
			for d := C.int(-1); C.snd_ctl_pcm_next_device(h, &d) == 0 && d >= 0; {
				for _, dir := range []C.snd_pcm_stream_t{
					C.SND_PCM_STREAM_PLAYBACK, C.SND_PCM_STREAM_CAPTURE,
				} {
					if r, ok := describe(C.GoString(card), c, d, dir); ok {
						_ = out.Encode(r)
					}
				}
			}
			C.snd_ctl_close(h)
		}
		C.free(unsafe.Pointer(card))
		C.free(unsafe.Pointer(ctl))
	}
}
