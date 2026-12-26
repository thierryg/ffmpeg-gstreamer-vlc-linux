// probe FILE: duration, bit rate, and one line for each stream.
package main

import (
	"fmt"
	"os"

	"github.com/asticode/go-astiav"
)

// BOOK:probe
func probe(url string) error {
	f := astiav.AllocFormatContext()
	defer f.Free()
	if err := f.OpenInput(url, nil, nil); err != nil {
		return err
	}
	defer f.CloseInput()
	if err := f.FindStreamInfo(nil); err != nil {
		return err
	}
	fmt.Printf("%s, %.2f s, %d kbit/s\n", f.InputFormat().Name(),
		float64(f.Duration())/float64(astiav.TimeBase), f.BitRate()/1000)
	for _, s := range f.Streams() {
		p := s.CodecParameters()
		fmt.Printf("#%d %s", s.Index(), p.CodecID().Name())
		switch p.MediaType() {
		case astiav.MediaTypeVideo:
			fmt.Printf(" %dx%d %s %.2f fps", p.Width(), p.Height(),
				p.PixelFormat().Name(), s.AvgFrameRate().Float64())
		case astiav.MediaTypeAudio:
			fmt.Printf(" %d Hz %d channels", p.SampleRate(), p.ChannelLayout().Channels())
		}
		fmt.Println()
	}
	return nil
}

// BOOK:end

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "usage: probe FILE")
		os.Exit(2)
	}
	astiav.SetLogLevel(astiav.LogLevelFatal)
	if err := probe(os.Args[1]); err != nil {
		fmt.Fprintf(os.Stderr, "%s: %v\n", os.Args[1], err)
		os.Exit(1)
	}
}
