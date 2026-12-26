// logjson.cpp: like c/logjson.c for FFmpeg and the application, GStreamer in a child process.
// The callback only queues; one thread formats and writes: the decoder never waits for the disk.
// g++ -std=c++23 -O2 -Wall -o logjson logjson.cpp $(pkg-config --cflags --libs libavformat
// libavcodec libavutil)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <print>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

// BOOK:log
struct Record {
    double ts;
    std::string level, source, component, msg;
};

/// Bounded queue + one writer. When it is full, records are counted, not waited for.
class Logger {
    std::mutex m_;
    std::condition_variable_any cv_;
    std::deque<Record> q_;
    std::size_t lost_ = 0;
    std::string job_ = std::getenv("JOB") ? std::getenv("JOB") : "-";
    std::jthread writer_{[this](std::stop_token stop) {
        std::unique_lock lock(m_);
        while (cv_.wait(lock, stop, [&] { return !q_.empty(); }) || !q_.empty()) {
            const Record r = std::move(q_.front());
            q_.pop_front();
            lock.unlock();
            std::println(
                R"({{"ts":{:.6f},"level":"{}","source":"{}","component":"{}",)"
                R"("job":"{}","msg":"{}"}})",
                r.ts, r.level, r.source, json(r.component), json(job_), json(r.msg));
            lock.lock();
        }
        if (lost_) std::println(stderr, "{} records lost", lost_);
    }};
// BOOK:end
    static std::string json(std::string_view s) {
        std::string o;
        for (const unsigned char c : s) {
            if (c == '"' || c == '\\') o += '\\';
            if (c < 32)
                o += std::format("\\u{:04x}", c);
            else
                o += static_cast<char>(c);
        }
        return o;
    }

// BOOK:log
public:
    void operator()(std::string level, std::string source, std::string component,
                    std::string msg) {
        const std::scoped_lock lock(m_);
        if (q_.size() >= 10000) {
            lost_++;
            return;
        }
        const auto t = std::chrono::system_clock::now().time_since_epoch();
        q_.push_back({std::chrono::duration<double>(t).count(), std::move(level),
                      std::move(source), std::move(component), std::move(msg)});
        cv_.notify_one();
    }
};
// BOOK:end

Logger *logger;  // a C callback has no object: one global pointer

void on_av(void *ctx, int level, const char *format, va_list args) {
    thread_local std::string line;
    if (level > av_log_get_level()) return;
    char part[1024];
    std::vsnprintf(part, sizeof part, format, args);
    line += part;
    if (!line.ends_with('\n')) return;  // one message can arrive in pieces
    line.pop_back();
    const AVClass *c = ctx ? *static_cast<AVClass **>(ctx) : nullptr;
    (*logger)(level <= AV_LOG_ERROR     ? "ERROR"
              : level <= AV_LOG_WARNING ? "WARN"
                                        : "INFO",
              "ffmpeg", c ? c->item_name(ctx) : "-", std::exchange(line, {}));
}

int decode(const char *file) {
    AVFormatContext *in = nullptr;
    const AVCodec *codec = nullptr;
    if (avformat_open_input(&in, file, nullptr, nullptr) ||
        avformat_find_stream_info(in, nullptr) < 0)
        return -1;
    const int n = av_find_best_stream(in, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (n < 0) return -1;
    AVCodecContext *c = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(c, in->streams[n]->codecpar);
    avcodec_open2(c, codec, nullptr);
    AVPacket *p = av_packet_alloc();
    AVFrame *f = av_frame_alloc();
    int frames = 0;
    for (bool end = false; !end;) {
        end = av_read_frame(in, p) < 0;
        if (end || p->stream_index == n) avcodec_send_packet(c, end ? nullptr : p);
        av_packet_unref(p);
        while (avcodec_receive_frame(c, f) == 0) frames++;
    }
    av_frame_free(&f), av_packet_free(&p), avcodec_free_context(&c), avformat_close_input(&in);
    return frames;
}

void gst(const std::string &file) {           // text of GST_DEBUG: 7 columns
    setenv("LOGJSON_FILE", file.c_str(), 1);  // no file name inside a shell command
    FILE *p = popen(
        "GST_DEBUG=2 GST_DEBUG_NO_COLOR=1 gst-launch-1.0 -q filesrc location=\"$LOGJSON_FILE\" ! "
        "qtdemux "
        "! h264parse ! avdec_h264 ! fakesink sync=false 2>&1",
        "r");
    for (char b[2048]; p && std::fgets(b, sizeof b, p);) {
        std::istringstream s(b);
        std::string t, pid, thread, level, category, where, msg;
        s >> t >> pid >> thread >> level >> category >> where;
        std::getline(s >> std::ws, msg);
        if (t.starts_with("0:"))
            (*logger)(level == "ERROR" ? "ERROR" : "WARN", "gst", category, msg);
    }
    if (p) pclose(p);
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    Logger log;
    logger = &log;
    av_log_set_level(AV_LOG_WARNING);
    av_log_set_callback(on_av);
    log("INFO", "app", "main", "start");
    std::thread g(gst, argv[1]);
    log("INFO", "app", "decode", std::format("libavcodec decoded {} frames", decode(argv[1])));
    g.join();
    av_log_set_callback(av_log_default_callback);
}
