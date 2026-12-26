// cam_enum.cpp: enumerate the libcamera cameras, their properties, controls and stream formats,
// then capture N frames from one of them.
// Build: g++ -std=c++23 -O2 -Wall -o cam_enum cam_enum.cpp 
//            $(pkg-config --cflags --libs libcamera)
// Usage: ./cam_enum               list only
//        ./cam_enum INDEX FRAMES  also capture, count, and measure
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <libcamera/libcamera.h>
#include <map>
#include <memory>
#include <mutex>
#include <print>
#include <sys/mman.h>
#include <vector>

using namespace libcamera;

// BOOK:list
static void describe(const std::shared_ptr<Camera> &cam, unsigned index)
{
    const ControlList &props = cam->properties();
    std::println("{}: {}", index, cam->id());
    std::println("   model: {}", props.get(properties::Model).value_or("unknown"));
    for (const auto &[id, value] : props)
        if (auto it = properties::properties.find(id); it != properties::properties.end())
            std::println("   property {} = {}", it->second->name(), value.toString());
    for (const auto &[id, info] : cam->controls())
        std::println("   control {} {}", id->name(), info.toString());

    // A role is an intention; the pipeline handler answers with a configuration that it supports
    for (StreamRole role : { StreamRole::Viewfinder, StreamRole::VideoRecording,
                             StreamRole::StillCapture, StreamRole::Raw }) {
        std::unique_ptr<CameraConfiguration> cfg = cam->generateConfiguration({ role });
        if (!cfg || cfg->empty()) {
            std::println("   role {}: not supported", static_cast<int>(role));
            continue;
        }
        const StreamConfiguration &s = cfg->at(0);
        std::println("   role {}: default {}", static_cast<int>(role), s.toString());
        for (const PixelFormat &f : s.formats().pixelformats()) {
            const SizeRange r = s.formats().range(f);
            std::println("      {} {} to {}, {} discrete sizes", f.toString(), r.min.toString(),
                         r.max.toString(), s.formats().sizes(f).size());
        }
    }
}
// BOOK:end

// BOOK:capture
class Capture {
public:
    explicit Capture(std::shared_ptr<Camera> c) : cam_(std::move(c)) {}
    ~Capture()
    {
        cam_->stop();
        cam_->requestCompleted.disconnect(this);
        requests_.clear();
        allocator_.reset();                       // buffers before the camera
        cam_->release();
    }
    int run(unsigned frames)
    {
        if (cam_->acquire()) // exclusive use; EBUSY if another process has it
            return std::println("camera is in use"), 1;
        auto cfg = cam_->generateConfiguration({ StreamRole::Viewfinder });
        StreamConfiguration &sc = cfg->at(0);
        sc.size = { 640, 480 };
        sc.bufferCount = 4;
        switch (cfg->validate()) {                // never configure an unvalidated configuration
        case CameraConfiguration::Valid: break;
        case CameraConfiguration::Adjusted: std::println("adjusted to {}", sc.toString()); break;
        case CameraConfiguration::Invalid: return std::println("invalid configuration"), 1;
        }
        if (cam_->configure(cfg.get()))
            return std::println("configure failed"), 1;
        std::println("capture {} stride {} size {}", sc.toString(), sc.stride, sc.frameSize);

        allocator_ = std::make_unique<FrameBufferAllocator>(cam_);
        if (allocator_->allocate(sc.stream()) < 0)
            return std::println("allocation failed"), 1;
        for (const auto &buffer : allocator_->buffers(sc.stream())) {
            std::println("   buffer: {} planes, dmabuf fd {}", buffer->planes().size(),
                         buffer->planes()[0].fd.get());
            auto req = cam_->createRequest();
            req->addBuffer(sc.stream(), buffer.get());
            requests_.push_back(std::move(req));
        }
        cam_->requestCompleted.connect(this, &Capture::completed);
        wanted_ = frames;
        if (cam_->start())
            return std::println("start failed"), 1;
        for (auto &r : requests_)
            cam_->queueRequest(r.get());
        std::unique_lock lock(m_);
        bool ok = cv_.wait_for(lock, std::chrono::seconds(10), [&] { return done_ >= wanted_; });
        if (done_ > 1)
            std::println("{} frames, {:.1f} fps, {} sequence gaps", done_,
                         (done_ - 1) * 1e9 / static_cast<double>(last_ - first_), gaps_);
        return ok ? 0 : 1;
    }

private:
    void completed(Request *req)                  // runs in the thread of the CameraManager
    {
        if (req->status() == Request::RequestCancelled)
            return;                               // happens during stop()
        const FrameMetadata &md = req->buffers().begin()->second->metadata();
        std::lock_guard lock(m_);
        if (done_ == 0)
            first_ = md.timestamp;
        else if (md.sequence != seq_ + 1)
            gaps_++;
        seq_ = md.sequence;
        last_ = md.timestamp;
        if (++done_ < wanted_) {
            req->reuse(Request::ReuseBuffers);    // give the same buffer back to the camera
            cam_->queueRequest(req);
        }
        cv_.notify_one();
    }

    std::shared_ptr<Camera> cam_;
    std::unique_ptr<FrameBufferAllocator> allocator_;
    std::vector<std::unique_ptr<Request>> requests_;
    std::mutex m_;
    std::condition_variable cv_;
    unsigned wanted_ = 0, done_ = 0, gaps_ = 0, seq_ = 0;
    uint64_t first_ = 0, last_ = 0;
};
// BOOK:end

// BOOK:main
int main(int argc, char **argv)
{
    CameraManager cm;                             // one instance per process
    // Direct: called in the libcamera thread. The default for a libcamera::Object receiver
    // is a queued message; without an event loop in this thread it would never run, and it would
    // keep the camera alive.
    cm.cameraAdded.connect(
        &cm, [](std::shared_ptr<Camera> c) { std::println("added {}", c->id()); },
        ConnectionTypeDirect);
    cm.cameraRemoved.connect(
        &cm, [](std::shared_ptr<Camera> c) { std::println("removed {}", c->id()); },
        ConnectionTypeDirect);
    if (int err = cm.start(); err)
        return std::println("CameraManager: error {}", err), 1;
    int rc = cm.cameras().empty() ? 1 : 0;
    std::println("libcamera {}: {} cameras", cm.version(), cm.cameras().size());
    unsigned i = 0;
    for (const auto &cam : cm.cameras())
        describe(cam, i++);
    if (argc > 2 && std::strtoul(argv[1], nullptr, 10) < i) {
        Capture cap(cm.cameras()[std::strtoul(argv[1], nullptr, 10)]);
        rc = cap.run(std::strtoul(argv[2], nullptr, 10));
    }
    cm.stop();                                    // all Camera references must be gone
    return rc;
}
// BOOK:end
