//! Read an HLS or DASH manifest, choose a rendition, download the latest segments.
//!     manifest URL KBPS COUNT OUT
use std::{env, error::Error, fs, io::Read};

type Res<T> = Result<T, Box<dyn Error>>;
struct Stream { rate: u64, init: Vec<String>, media: Vec<String> }

fn get(url: &str) -> Res<Vec<u8>> {
    let mut b = Vec::new();
    ureq::get(url).call()?.into_reader().take(200 << 20).read_to_end(&mut b)?; // with a limit
    Ok(b)
}

/// Enough for a file name next to the manifest; the crate `url` handles all cases.
fn join(base: &str, name: &str) -> String {
    if name.contains("://") {
        return name.into();
    }
    format!("{}/{name}", base.rsplit_once('/').unwrap().0)
}

fn choose<T>(mut list: Vec<(u64, T)>, kbps: u64) -> Option<(u64, T)> {
    list.sort_by_key(|r| r.0);
    let i = list.iter().rposition(|r| r.0 <= kbps * 800).unwrap_or(0);
    (i < list.len()).then(|| list.swap_remove(i))
}

fn attribute<'a>(line: &'a str, name: &str) -> Option<&'a str> {
    let (_, v) = line.split_once(&format!("{name}="))?;
    v.trim_start_matches('"').split(['"', ',']).next()
}

fn hls(mut url: String, mut text: String, kbps: u64) -> Res<Stream> {
    let mut rate = 0;
    if text.contains("#EXT-X-STREAM-INF") {
        let lines: Vec<&str> = text.lines().collect();
        let list = lines.windows(2).filter(|w| w[0].starts_with("#EXT-X-STREAM-INF"))
            .filter_map(|w| Some((attribute(w[0], ":BANDWIDTH").or(attribute(w[0], ",BANDWIDTH"))?
                                      .parse().ok()?, w[1]))).collect();
        let (r, uri) = choose(list, kbps).ok_or("no variant")?;
        (rate, url) = (r, join(&url, uri));
        text = String::from_utf8(get(&url)?)?;
    }
    let init = text.lines().filter(|l| l.starts_with("#EXT-X-MAP"))
        .filter_map(|l| attribute(l, "URI"));
    let media = text.lines().filter(|l| !l.is_empty() && !l.starts_with('#'));
    let full = |u| join(&url, u);
    Ok(Stream { rate, init: init.map(full).collect(), media: media.map(full).collect() })
}

// BOOK:parse
fn dash(url: &str, text: &str, kbps: u64) -> Res<Stream> {
    let doc = roxmltree::Document::parse(text)?;
    let list = doc.descendants().filter(|n| n.tag_name().name() == "Representation")
        .filter(|n| n.has_attribute("width"))                // video
        .filter_map(|n| Some((n.attribute("bandwidth")?.parse().ok()?, n))).collect();
    let (rate, rep) = choose(list, kbps).ok_or("no video")?;
    // The nearest template: ancestors() starts with the node itself.
    let t = rep.ancestors().flat_map(|n| n.children())
        .find(|n| n.tag_name().name() == "SegmentTemplate").ok_or("no SegmentTemplate")?;
    let number = |n: roxmltree::Node, a: &str, d: usize| {
        n.attribute(a).and_then(|v| v.parse().ok()).unwrap_or(d)
    };
    let count: usize = t.descendants().filter(|n| n.tag_name().name() == "S")
        .map(|s| number(s, "r", 0) + 1).sum();
    let name = |pattern: &str, n: usize| {
        let p = pattern.replace("$RepresentationID$", rep.attribute("id").unwrap_or(""));
        let mut parts: Vec<String> = p.split('$').map(String::from).collect();
        if let Some(x) = parts.iter_mut().find(|x| x.starts_with("Number")) {
            let digits = x.trim_start_matches("Number%0").trim_end_matches('d');
            let width = digits.parse().unwrap_or(1);
            *x = format!("{n:0width$}");
        }
        join(url, &parts.concat())
    };
    let first = number(t, "startNumber", 1);
    let pattern = |a| t.attribute(a).unwrap_or("");
    let media = (first..first + count).map(|n| name(pattern("media"), n)).collect();
    Ok(Stream { rate, init: vec![name(pattern("initialization"), 0)], media })
}
// BOOK:end

fn main() -> Res<()> {
    let a: Vec<String> = env::args().collect();
    let [_, url, kbps, count, out] = &a[..] else {
        return Err("usage: manifest URL KBPS COUNT OUT".into());
    };
    let (text, count) = (String::from_utf8(get(url)?)?, count.parse::<usize>()?);
    let s = if text.starts_with("#EXTM3U") {
        hls(url.clone(), text, kbps.parse()?)?
    } else {
        dash(url, &text, kbps.parse()?)?
    };
    let last = &s.media[s.media.len().saturating_sub(count)..];
    let data = s.init.iter().chain(last).map(|u| get(u)).collect::<Res<Vec<_>>>()?.concat();
    println!("rendition {} bit/s, {} of {} segments, {} bytes", s.rate, last.len(),
             s.media.len(), data.len());
    Ok(fs::write(out, data)?)
}
