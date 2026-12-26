# API Quick Reference

The functions used in this book, by library. The chapters explain them; this appendix helps to find a name.


## Six languages: media

### Control of a process in six languages

| Language | Start | Lines of stdout | Stop | Wait |
|---|---|---|---|---|
| C, C++ | `posix_spawnp()` | `fdopen()`, `fgets()` | `kill(pid, SIGINT)` | `waitpid()` |
| Go | `exec.CommandContext()` | `StdoutPipe()`, `bufio.Scanner` | `Cancel`, `WaitDelay` | `Wait()` |
| Rust | `Command::spawn()` | `BufReader::lines()` | `kill()` is SIGKILL; write `q` | `wait()` |
| Python | `create_subprocess_exec()` | `async for line in p.stdout` | `send_signal()` | `await p.wait()` |
| Node.js | `spawn()` | `readline.createInterface()` | `signal`, `killSignal` | event `close` |

### GStreamer calls in six languages

| C | Go (go-gst) | Rust | Python | Node.js (node-gtk) |
|---|---|---|---|---|
| `gst_parse_launch()` | `gst.ParseLaunch()` | `gst::parse::launch()` | `Gst.parse_launch()` | `Gst.parseLaunch()` |
| `gst_bus_timed_pop_filtered()` | `TimedPopFiltered()` | `timed_pop_filtered()` | `timed_pop_filtered()` | `popFiltered()` |
| `gst_element_send_event()` | `SendEvent()` | `send_event()` | `send_event()` | `sendEvent()` |
| `gst_app_sink_try_pull_sample()` | `TryPullSample()` | `try_pull_sample()` | `try_pull_sample()` | `tryPullSample()` |
| `gst_app_src_push_buffer()` | `PushBuffer()` | `push_buffer()` | `push_buffer()` | `pushBuffer()` |


## Six languages: devices

| Function | Library | Role |
|---|---|---|
| `memfd_create`, `fcntl(F_ADD_SEALS)` | libc | Anonymous shared memory with a protected size |
| `sendmsg`, `recvmsg`, `CMSG_*` | libc | Transfer of descriptors with `SCM_RIGHTS` |
| `wait4` | libc | CPU time and peak memory of one child |
| `napi_create_external_buffer` | Node-API | Buffer of Node.js on memory of C |
| `av_log_set_callback`, `av_log_format_line2` | libavutil | Receive the messages of FFmpeg |
| `gst_debug_add_log_function` | GStreamer | Receive the messages of GStreamer |


## Six languages: network

| Function | Purpose |
|---|---|
| `srt_setsockflag(SRTO_PBKEYLEN)` | Length of the AES key; necessary with some other implementations |
| `srt.Dial()`, `srt.Listen()`, `Listener.Accept()` | SRT in Go (`gosrt`); the accept function decides for each request |
| `SrtSocket::builder().call()`, `.listen_on()` | SRT in Rust (`srt-tokio`), a `Sink` and a `Stream` |
| `rtc::PeerConnection::addTrack()`, `Track::send()` | libdatachannel: send complete RTP packets |
| `webrtc.NewTrackLocalStaticRTP()` | Pion: a track that forwards RTP |
| `MediaPlayer()`, `addTransceiver()` | aiortc: a file or a device as a source |


## FFmpeg

| Function | Purpose |
|---|---|
| `avformat_open_input`, `avformat_find_stream_info` | Open a source and discover its streams |
| `av_find_best_stream` | Choose a stream and its decoder |
| `av_read_frame` | Read one compressed packet |
| `av_seek_frame`, `avformat_seek_file` | Move to a key frame |
| `avcodec_send_packet`, `avcodec_receive_frame` | Decode |
| `avcodec_send_frame`, `avcodec_receive_packet` | Encode |
| `avcodec_flush_buffers` | Reset a decoder after a seek |
| `avformat_alloc_output_context2`, `avformat_new_stream` | Create an output |
| `avformat_write_header`, `av_interleaved_write_frame`, `av_write_trailer` | Write a container |
| `avio_alloc_context` | Custom input or output |
| `av_packet_rescale_ts`, `av_rescale_q` | Convert time stamps |
| `av_frame_get_buffer`, `av_frame_make_writable` | Allocate a frame, get exclusive data |
| `av_packet_unref`, `av_frame_unref` | Release a reference |
| `avfilter_graph_parse_ptr`, `avfilter_graph_config` | Build a filter graph |
| `av_buffersrc_add_frame_flags`, `av_buffersink_get_frame` | Feed and read a graph |
| `sws_scale_frame`, `swr_convert_frame` | Convert pictures, convert sound |
| `av_bsf_send_packet`, `av_bsf_receive_packet` | Bitstream filter |
| `av_opt_set`, `av_dict_set` | Set options |
| `av_log_set_callback`, `av_log_format_line2` | Redirect the logs |
| `av_hwdevice_ctx_create`, `av_hwdevice_ctx_create_derived` | Open a GPU, share it |
| `avcodec_get_hw_config` | Hardware support of a codec |
| `av_hwframe_ctx_init`, `av_hwframe_get_buffer` | Pool of GPU surfaces |
| `av_hwframe_transfer_data`, `av_hwframe_map` | Copy or map a GPU surface |
| `av_strerror` | Text of an error |


## GStreamer

| Function | Purpose |
|---|---|
| `gst_init`, `gst_parse_launch` | Start the library; build a pipeline from text |
| `gst_element_factory_find`, `gst_element_factory_make` | Test and create an element |
| `gst_bin_add`, `gst_element_link`, `gst_element_sync_state_with_parent` | Build the graph, also during the run |
| `gst_element_set_state`, `gst_element_get_state` | Change and read the state |
| `gst_bus_add_watch`, `gst_bus_timed_pop_filtered` | Receive messages in the main loop, or wait for them |
| `gst_message_parse_error` | Read an error and its debug text |
| `gst_element_query_position`, `gst_element_query_duration`, `gst_element_seek` | Position, duration, seek |
| `gst_bin_recalculate_latency` | Distribute the latency after a `LATENCY` message |
| `gst_element_request_pad_simple`, `gst_element_release_request_pad` | Request and release a pad |
| `gst_pad_add_probe` | Observe, modify, or block a pad |
| `gst_pad_get_current_caps`, `gst_pad_query_caps` | Negotiated format; possible formats |
| `gst_caps_from_string`, `gst_caps_to_string`, `gst_caps_intersect` | Work with caps |
| `gst_buffer_map`, `gst_video_frame_map` | Access to bytes; access to planes with strides |
| `gst_buffer_pool_acquire_buffer` | Take a recycled buffer |
| `gst_app_src_push_buffer`, `gst_app_sink_try_pull_sample` | Exchange buffers with the program |
| `gst_segment_to_running_time` | Convert a time stamp to the common time line |
| `gst_discoverer_discover_uri` | Describe a file or a stream |
| `gst_device_monitor_get_devices`, `gst_device_create_element` | List devices; create the source of a device |
| `gst_plugin_feature_set_rank` | Change the priority of an element |
| `GST_DEBUG_BIN_TO_DOT_FILE` | Write the graph of the pipeline |


## LibVLC and VLC

| Function | Purpose |
|---|---|
| `libvlc_new`, `libvlc_release` | Create and release the instance |
| `libvlc_media_new_path`, `libvlc_media_new_location` | Media from a file or a URL |
| `libvlc_media_new_callbacks` | Media read by your functions |
| `libvlc_media_add_option` | Option for one media, `:network-caching=200` |
| `libvlc_media_parse_with_options` | Read the headers without playback |
| `libvlc_media_tracks_get`, `libvlc_media_tracks_release` | List of the tracks |
| `libvlc_media_get_stats` | Decoded, displayed, and lost pictures |
| `libvlc_media_player_new_from_media` | Player for one media |
| `libvlc_media_player_play`, `_set_pause`, `_stop` | Control; `stop` is blocking |
| `libvlc_media_player_get_time`, `_set_time` | Position, in ms |
| `libvlc_media_player_set_xwindow` | Draw in an X11 window |
| `libvlc_media_player_event_manager`, `libvlc_event_attach` | Events |
| `libvlc_video_set_callbacks`, `libvlc_video_set_format_callbacks` | Pictures in memory |
| `libvlc_audio_set_callbacks`, `libvlc_audio_set_format` | Samples in memory |
| `libvlc_audio_output_list_get`, `libvlc_audio_output_device_set` | Audio outputs and devices |
| `libvlc_media_player_set_equalizer` | Equalizer |
| `libvlc_media_player_set_renderer` | Send to a Chromecast |
| `libvlc_log_set`, `libvlc_log_unset` | Log callback |


## Device enumeration

| Function | Purpose |
|---|---|
| `snd_card_next`, `snd_card_get_name`, `snd_card_get_longname` | Iterate over the ALSA cards and read their names |
| `snd_ctl_open`, `snd_ctl_card_info`, `snd_ctl_pcm_next_device`, `snd_ctl_pcm_info` | List PCM devices without opening a stream |
| `snd_device_name_hint`, `snd_device_name_get_hint`, `snd_device_name_free_hint` | List the names of the ALSA configuration |
| `snd_pcm_hw_params_any`, `snd_pcm_hw_params_test_format`, `_rate`, `_channels` | Query the capabilities of a PCM |
| `snd_pcm_avail_delay`, `snd_pcm_recover`, `snd_pcm_state` | Diagnose an audio stream |
| `snd_ctl_subscribe_events`, `snd_ctl_wait`, `snd_ctl_read` | Follow jacks, volumes, and the end of a card |
| `pw_context_connect`, `pw_core_get_registry`, `pw_registry_add_listener` | Follow the objects of PipeWire |
| `pw_registry_bind`, `pw_node_enum_params`, `spa_format_parse` | Read the details and formats of an object |
| `pw_core_sync` | Know that all the earlier answers have arrived |
| `pw_stream_new_simple`, `pw_stream_connect`, `pw_stream_get_time_n` | Open a stream and read its delay |
| `VIDIOC_QUERYCAP`, `VIDIOC_ENUM_FMT`, `VIDIOC_ENUM_FRAMESIZES`, `VIDIOC_ENUM_FRAMEINTERVALS` | Role and formats of a V4L2 node |
| `VIDIOC_QUERY_EXT_CTRL`, `VIDIOC_QUERYMENU` | Controls of a V4L2 node |
| `MEDIA_IOC_DEVICE_INFO`, `MEDIA_IOC_G_TOPOLOGY` | Graph of the Media Controller |
| `libcamera::CameraManager::cameras`, `cameraAdded`, `cameraRemoved` | List and follow the cameras |
| `Camera::acquire`, `generateConfiguration`, `configure`, `createRequest`, `queueRequest` | Capture with libcamera |
| `drmGetDevices2`, `drmModeGetResources`, `drmModeGetConnectorCurrent` | DRM devices, nodes, and screens |
| `udev_enumerate_scan_devices`, `udev_monitor_new_from_netlink`, `udev_device_get_property_value` | Discovery and hotplug with libudev |
| `gst_device_monitor_new`, `gst_device_monitor_set_show_all_devices`, `gst_device_create_element` | Devices of all the GStreamer providers |
| `gst_pad_add_probe`, `gst_query_new_latency`, `gst_debug_add_log_function` | Statistics, latency, and log inside a GStreamer application |
| `av_log_set_callback`, `av_log_format_line2`, `AVCodecContext.get_format` | Log and hardware status inside an FFmpeg application |
| `libvlc_log_set`, `libvlc_log_get_context`, `libvlc_media_get_stats` | Log and counters inside a LibVLC application |


## Acceleration and memory

| Function | Purpose |
|---|---|
| `vaInitialize`, `vaTerminate` | Load and release the VA-API driver of a display |
| `vaQueryConfigProfiles`, `vaQueryConfigEntrypoints` | List the profiles, and the operations of a profile |
| `vaGetConfigAttributes` | Read the limits: formats, sizes, rate control |
| `vaCreateConfig`, `vaCreateContext` | Choose an operation, bind it to surfaces |
| `vaCreateSurfaces`, `vaDestroySurfaces` | Allocate, import, and release pictures |
| `vaBeginPicture`, `vaRenderPicture`, `vaEndPicture` | Submit the work for one picture |
| `vaSyncSurface` | Wait for the end of the work on a surface |
| `vaMapBuffer`, `vaUnmapBuffer` | Access a buffer or an image with the CPU |
| `vaExportSurfaceHandle` | Export a surface as DMA-BUF |
| `cuvidGetDecoderCaps` | Capabilities of NVDEC for a codec, chroma, and depth |
| `nvEncOpenEncodeSessionEx`, `nvEncGetEncodeCaps` | Open an NVENC session and read its capabilities |
| `MFXLoad`, `MFXEnumImplementations`, `MFXCreateSession` | Find an Intel VPL runtime, read its codecs, open it |
| `vkGetPhysicalDeviceQueueFamilyProperties2` | Find the video queues of a Vulkan device |
| `VIDIOC_REQBUFS`, `VIDIOC_EXPBUF` | Allocate V4L2 buffers, export one as DMA-BUF |
| `VIDIOC_QBUF`, `VIDIOC_DQBUF`, `VIDIOC_ENCODER_CMD` | Exchange buffers with a V4L2 codec, drain it |
| `DMA_BUF_IOCTL_SYNC` | Announce the start and the end of a CPU access |
| `DMA_HEAP_IOCTL_ALLOC`, `UDMABUF_CREATE` | Create a DMA-BUF from a heap or from a memfd |
| `__builtin_cpu_supports` | Test a CPU extension at run time (GCC, Clang) |


## Logging and diagnostics

| Function | Purpose |
|---|---|
| `av_log()`, `av_log_set_level()`, `av_log_get_level()` | write a message; set and read the threshold |
| `av_log_set_callback()` | receive the messages of the FFmpeg libraries |
| `av_log_format_line2()` | format a line as the default callback does |
| `GST_DEBUG_CATEGORY_INIT()` | create a debug category |
| `GST_DEBUG_OBJECT()`, `GST_WARNING_OBJECT()`, `GST_ERROR_OBJECT()` | write a log line about an object |
| `gst_debug_add_log_function()`, `gst_debug_remove_log_function()` | receive the GStreamer messages |
| `gst_debug_set_default_threshold()` | level from the code |
| `GST_DEBUG_BIN_TO_DOT_FILE()` | write the graph of a bin |
| `libvlc_log_set()`, `libvlc_log_unset()` | receive the VLC messages |
| `libvlc_log_get_context()` | module, file, and line of a VLC message |


## Network protocols

| Function | Purpose |
|---|---|
| `setsockopt(IP_ADD_MEMBERSHIP)` | Join a multicast group on one interface |
| `setsockopt(SO_RCVBUF)`, `SO_RXQ_OVFL` | Receive buffer; counter of dropped datagrams |
| `setsockopt(IP_TOS)` | DSCP mark |
| `setsockopt(TCP_NODELAY)`, `TCP_NOTSENT_LOWAT` | Send at once; limit the unsent data |
| `srt_startup()`, `srt_cleanup()` | Start and stop libsrt |
| `srt_create_socket()`, `srt_setsockflag()` | Socket and options: `SRTO_LATENCY`, `SRTO_PASSPHRASE` |
| `srt_bind()`, `srt_listen()`, `srt_accept()`, `srt_connect()` | Listener and caller |
| `srt_sendmsg2()`, `srt_recvmsg()` | Live messages of up to 1316 bytes |
| `srt_bstats()` | RTT, losses, retransmissions |
| `gst_pad_add_probe()` | Observe the buffers of a pad |
| `gst_query_new_latency()`, `gst_query_parse_latency()` | Declared latency of a pipeline |


## Real-time communication and other libraries

| Function | Purpose |
|---|---|
| `mpv_create`, `mpv_initialize` | Create a libmpv player; set the options between the two |
| `mpv_command`, `mpv_wait_event` | Send a command; receive every notification |
| `mpv_get_property_string` | Read a property, such as `hwdec-current` |
| `ma_context_get_devices` | List the audio devices with miniaudio |
| `ma_device_init`, `ma_device_start` | Open a device and start its real-time callback |
| `RTCPeerConnection.createOffer`, `setLocalDescription` | Start a WebRTC negotiation (browser, aiortc, Pion) |
| `RTCPeerConnection.getStats` | Statistics of a call |
| `TrackLocalStaticRTP.WriteRTP` (Pion) | Forward a packet to all the subscribers of a track |
