// manifest.cpp: read an HLS or DASH manifest, choose a rendition, download the latest segments.
//   manifest URL KBPS COUNT OUT
// Build: g++ -std=c++23 -O2 -Wall -I../c manifest.cpp -o manifest
#include "http.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <memory>
#include <print>
#include <ranges>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

struct Stream {
    long rate = 0;
    std::vector<std::string> init, media;
};

std::string get(const std::string &url) {
    std::size_t n = 0;
    std::unique_ptr<char, decltype(&free)> b(http(url.c_str(), nullptr, nullptr, &n), &free);
    if (!b) throw std::runtime_error("cannot download " + url);
    return {b.get(), n};
}

std::string join(const std::string &base, const std::string &ref) {
    return ref.contains("://") ? ref : base.substr(0, base.rfind('/') + 1) + ref;
}

/// std::map is sorted: the last key below the limit, or the first one.
template <class T> const auto &choose(const std::map<long, T> &m, long kbps) {
    auto it = m.upper_bound(kbps * 800);
    return *(it == m.begin() ? it : std::prev(it));
}

auto matches(const std::string &text, const std::regex &re) {
    return std::ranges::subrange(std::sregex_iterator(text.begin(), text.end(), re),
                                 std::sregex_iterator());
}

Stream hls(std::string url, std::string text, long kbps) {
    static const std::regex variant(
        R"(#EXT-X-STREAM-INF:(?:[^\n]*,)?BANDWIDTH=(\d+)[^\n]*\n([^#\s][^\r\n]*))"),
        map_uri(R"re(#EXT-X-MAP:URI="([^"]+)")re"), line(R"((?:^|\n)([^#\s][^\r\n]*))");
    Stream s;
    std::map<long, std::string> found;
    for (const auto &m : matches(text, variant)) found[std::stol(m[1])] = m[2];
    if (!found.empty()) {
        const auto &[rate, uri] = choose(found, kbps);
        s.rate = rate, url = join(url, uri), text = get(url);
    }
    for (const auto &m : matches(text, map_uri)) s.init.push_back(join(url, m[1]));
    for (const auto &m : matches(text, line)) s.media.push_back(join(url, m[1]));
    return s;
}

std::string attribute(const std::string &tag, const std::string &name,
                      std::string otherwise = "") {
    std::smatch m;
    return std::regex_search(tag, m, std::regex("\\s" + name + "=\"([^\"]*)\"")) ? m[1].str()
                                                                                 : otherwise;
}

// BOOK:parse
Stream dash(const std::string &url, const std::string &text, long kbps) {
    static const std::regex rep(R"(<Representation [^>]*\swidth=[^>]*>)"),
        segment(R"(<S [^>]*>)"), number(R"(\$Number(?:%0(\d+)d)?\$)");
    std::map<long, std::pair<std::string, std::size_t>> found; // tag and position
    for (const auto &m : matches(text, rep))
        found[std::stol(attribute(m.str(), "bandwidth"))] = {
            m.str(), static_cast<std::size_t>(m.position())};
    if (found.empty()) throw std::runtime_error("no video in the manifest");
    const auto &[rate, where] = choose(found, kbps);
    const auto at = text.find("<SegmentTemplate", where.second);
    const auto t = text.substr(at, text.find("</SegmentTemplate>", at) - at);
    const auto head = t.substr(0, t.find('>') + 1);
    const auto name = [&](std::string p, int n) {
        std::smatch m;
        if (const auto i = p.find("$RepresentationID$"); i != p.npos)
            p.replace(i, 18, attribute(where.first, "id"));
        if (std::regex_search(p, m, number))
            p = m.prefix().str() + std::format("{:0{}}", n, m[1].matched ? std::stoi(m[1]) : 1) +
                m.suffix().str();
        return join(url, p);
    };
    Stream s{rate, {name(attribute(head, "initialization"), 0)}, {}};
    int n = std::stoi(attribute(head, "startNumber", "1"));
    for (const auto &m : matches(t, segment))
        for (int r = std::stoi(attribute(m.str(), "r", "0")); r >= 0; r--)
            s.media.push_back(name(attribute(head, "media"), n++));
    return s;
}
// BOOK:end

int main(int argc, char **argv) try {
    if (argc != 5) return std::println(stderr, "usage: manifest URL KBPS COUNT OUT"), 2;
    const std::string url = argv[1], text = get(url);
    const auto s = text.starts_with("#EXTM3U") ? hls(url, text, std::stol(argv[2]))
                                               : dash(url, text, std::stol(argv[2]));
    const auto total = std::ssize(s.media), first = std::max(total - std::stol(argv[3]), 0L);
    std::ofstream out(argv[4], std::ios::binary);
    for (const auto &u : s.init) out << get(u);
    for (const auto &u : s.media | std::views::drop(first)) out << get(u);
    std::println("rendition {} bit/s, {} of {} segments, {} bytes", s.rate, total - first, total,
                 static_cast<long>(out.tellp()));
} catch (const std::exception &e) {
    std::println(stderr, "{}", e.what());
    return 1;
}
