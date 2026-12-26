// scenecut finds the cuts of a video with go-astiav. Usage: scenecut FILE [THRESHOLD]
package main

import (
	"errors"
	"fmt"
	"log"
	"os"
	"strconv"

	"github.com/asticode/go-astiav"
)

const width, height = 160, 90

// BOOK:decode
// decode calls fn for each decoded frame. The frame is reused: do not keep it.
func decode(url string, fn func(f *astiav.Frame, seconds float64) error) error {
	in := astiav.AllocFormatContext()
	defer in.Free()
	if err := in.OpenInput(url, nil, nil); err != nil {
		return fmt.Errorf("open %s: %w", url, err)
	}
	defer in.CloseInput()
	if err := in.FindStreamInfo(nil); err != nil {
		return err
	}
	st, codec, err := in.FindBestStream(astiav.MediaTypeVideo, -1, -1)
	if err != nil {
		return err
	}
	dec := astiav.AllocCodecContext(codec)
	defer dec.Free() // the garbage collector does not know the C objects
	if err := st.CodecParameters().ToCodecContext(dec); err != nil {
		return err
	}
	dec.SetThreadCount(0)
	if err := dec.Open(codec, nil); err != nil {
		return err
	}
	pkt, frame := astiav.AllocPacket(), astiav.AllocFrame()
	defer pkt.Free()
	defer frame.Free()
	for end := false; !end; {
		if err := in.ReadFrame(pkt); errors.Is(err, astiav.ErrEof) {
			end = true
		} else if err != nil {
			return err
		}
		if !end && pkt.StreamIndex() != st.Index() {
			pkt.Unref()
			continue
		}
		send := pkt
		if end {
			send = nil // drain
		}
		if err := dec.SendPacket(send); err != nil {
			return err
		}
		pkt.Unref()
		for {
			err := dec.ReceiveFrame(frame)
			if errors.Is(err, astiav.ErrEagain) || errors.Is(err, astiav.ErrEof) {
				break
			} else if err != nil {
				return err
			}
			if err := fn(frame, float64(frame.Pts())*st.TimeBase().Float64()); err != nil {
				return err
			}
			frame.Unref()
		}
	}
	return nil
}
// BOOK:end

func main() {
	if len(os.Args) < 2 {
		log.Fatalf("usage: %s FILE [THRESHOLD]", os.Args[0])
	}
	limit := 25.0
	if len(os.Args) > 2 {
		limit, _ = strconv.ParseFloat(os.Args[2], 64)
	}
	var sws *astiav.SoftwareScaleContext
	gray := astiav.AllocFrame()
	defer gray.Free()
	var before []byte
	n, cuts := 0, 0
	err := decode(os.Args[1], func(f *astiav.Frame, t float64) (err error) {
		if sws == nil {
			sws, err = astiav.CreateSoftwareScaleContext(f.Width(), f.Height(), f.PixelFormat(),
				width, height, astiav.PixelFormatGray8,
				astiav.NewSoftwareScaleContextFlags(astiav.SoftwareScaleContextFlagArea))
			if err != nil {
				return err
			}
		}
		if err := sws.ScaleFrame(f, gray); err != nil {
			return err
		}
		now, err := gray.Data().Bytes(1) // copy without padding
		if err != nil {
			return err
		}
		sum := 0
		for i := range before {
			sum += max(int(now[i])-int(before[i]), int(before[i])-int(now[i]))
		}
		if d := float64(sum) / (width * height); d > limit {
			fmt.Printf("cut at %.3f s (difference %.1f)\n", t, d)
			cuts++
		}
		before = now
		n++
		return nil
	})
	if sws != nil {
		sws.Free()
	}
	if err != nil {
		log.Fatal(err)
	}
	fmt.Printf("%d frames, %d cuts\n", n, cuts)
}
