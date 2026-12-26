// gst_raii.hpp: a small C++23 layer over the C API. Ownership in the types, errors as values.
#pragma once
#include <chrono>
#include <expected>
#include <cstdint>
#include <gst/gst.h>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace gstx {

// BOOK:ptr
template <auto Free> struct Deleter {
    template <class T> void operator()(T *p) const noexcept { Free(p); }
};
template <class T> using Object = std::unique_ptr<T, Deleter<gst_object_unref>>;
using Caps = std::unique_ptr<GstCaps, Deleter<gst_caps_unref>>;
using Sample = std::unique_ptr<GstSample, Deleter<gst_sample_unref>>;
using Message = std::unique_ptr<GstMessage, Deleter<gst_message_unref>>;
using String = std::unique_ptr<gchar, Deleter<g_free>>;

struct Error {
    std::string source, text;
};
// BOOK:end

// Read access to a buffer, released at the end of the scope.
class ReadMap {
    GstBuffer *buf_;
    GstMapInfo info_{};
    bool ok_;

public:
    explicit ReadMap(GstBuffer *b) : buf_{b}, ok_{!!gst_buffer_map(b, &info_, GST_MAP_READ)} {}
    ~ReadMap() { if (ok_) gst_buffer_unmap(buf_, &info_); }
    ReadMap(const ReadMap &) = delete;
    ReadMap &operator=(const ReadMap &) = delete;
    explicit operator bool() const { return ok_; }
    std::span<const std::uint8_t> bytes() const { return {info_.data, info_.size}; }
};

// BOOK:pipeline
class Pipeline {
    Object<GstElement> p_;
    explicit Pipeline(GstElement *p) : p_{p} {}

public:
    static std::expected<Pipeline, Error> parse(const std::string &description)
    {
        GError *e = nullptr;
        GstElement *p = gst_parse_launch(description.c_str(), &e);
        if (e) {
            Error err{"parse", e->message};
            g_error_free(e);
            if (p) gst_object_unref(p);
            return std::unexpected{std::move(err)};
        }
        return Pipeline{p};
    }
    Pipeline(Pipeline &&) = default;
    Pipeline &operator=(Pipeline &&) = default;
    ~Pipeline() { if (p_) gst_element_set_state(p_.get(), GST_STATE_NULL); }

    GstElement *get() const { return p_.get(); }
    Object<GstElement> element(std::string_view name) const
    {
        return Object<GstElement>{
            gst_bin_get_by_name(GST_BIN(p_.get()), std::string{name}.c_str())};
    }

    // Change the state and wait for the end of the change (preroll for PAUSED).
    std::expected<void, Error> set_state(GstState s, std::chrono::nanoseconds limit)
    {
        gst_element_set_state(p_.get(), s);
        if (gst_element_get_state(p_.get(), nullptr, nullptr, limit.count())
                == GST_STATE_CHANGE_SUCCESS)
            return {};
        if (auto e = pop_error()) return std::unexpected{std::move(*e)};
        return std::unexpected{Error{"pipeline", "state change failed or timed out"}};
    }
    std::optional<Error> pop_error() const
    {
        Object<GstBus> bus{gst_element_get_bus(p_.get())};
        Message m{gst_bus_pop_filtered(bus.get(), GST_MESSAGE_ERROR)};
        if (!m) return std::nullopt;
        GError *e = nullptr;
        gst_message_parse_error(m.get(), &e, nullptr);
        Error r{GST_OBJECT_NAME(m->src), e->message};
        g_error_free(e);
        return r;
    }
};
// BOOK:end
}  // namespace gstx
