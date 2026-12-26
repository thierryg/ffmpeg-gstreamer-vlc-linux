// hotplug_netlink.go: read the uevents of the kernel from a netlink socket. No library.
// Build: go build -o hotplug_netlink hotplug_netlink.go      Usage: ./hotplug_netlink [SECONDS]
package main

import (
	"bytes"
	"context"
	"fmt"
	"os"
	"os/signal"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// BOOK:uevent
type uevent struct {
	action, devpath string
	env             map[string]string
}

// A kernel uevent is "ACTION@DEVPATH", then KEY=VALUE strings, all separated by NUL bytes.
func parse(b []byte) (uevent, bool) {
	fields := bytes.Split(bytes.TrimRight(b, "\x00"), []byte{0})
	action, path, ok := strings.Cut(string(fields[0]), "@")
	if !ok {
		return uevent{}, false
	}
	e := uevent{action, path, map[string]string{}}
	for _, f := range fields[1:] {
		if k, v, ok := strings.Cut(string(f), "="); ok {
			e.env[k] = v
		}
	}
	return e, true
}

func listen(ctx context.Context) (<-chan uevent, error) {
	const kernelGroup = 1 // group 2 carries the events of udevd, in a private binary format
	fd, err := syscall.Socket(syscall.AF_NETLINK, syscall.SOCK_RAW|syscall.SOCK_CLOEXEC,
		syscall.NETLINK_KOBJECT_UEVENT)
	if err != nil {
		return nil, err
	}
	if err = syscall.Bind(fd, &syscall.SockaddrNetlink{Family: syscall.AF_NETLINK,
		Groups: kernelGroup}); err != nil {
		return nil, err
	}
	// A receive timeout lets the loop notice the end of the context
	tv := syscall.NsecToTimeval((200 * time.Millisecond).Nanoseconds())
	_ = syscall.SetsockoptTimeval(fd, syscall.SOL_SOCKET, syscall.SO_RCVTIMEO, &tv)
	out := make(chan uevent)
	go func() {
		defer close(out)
		defer syscall.Close(fd)
		buf := make([]byte, 64*1024)
		for ctx.Err() == nil {
			n, from, err := syscall.Recvfrom(fd, buf, 0)
			if err != nil {
				continue // EAGAIN; ENOBUFS means that events were lost: enumerate again
			}
			if sa, ok := from.(*syscall.SockaddrNetlink); !ok || sa.Pid != 0 {
				continue // only the kernel has port id 0: ignore forged messages
			}
			if e, ok := parse(buf[:n]); ok {
				out <- e
			}
		}
	}()
	return out, nil
}

// BOOK:end

func main() {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	if len(os.Args) > 1 {
		s, _ := strconv.Atoi(os.Args[1])
		var cancel context.CancelFunc
		ctx, cancel = context.WithTimeout(ctx, time.Duration(s)*time.Second)
		defer cancel()
	}
	events, err := listen(ctx)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	fmt.Println("ready")
	media := map[string]bool{"sound": true, "video4linux": true, "media": true, "drm": true,
		"usb": true}
	for e := range events {
		if s := e.env["SUBSYSTEM"]; media[s] && (e.env["DEVNAME"] != "" || s == "drm") {
			fmt.Printf("%-7s %-12s %-22s %s\n", e.action, s, "/dev/"+e.env["DEVNAME"], e.devpath)
		}
	}
}
