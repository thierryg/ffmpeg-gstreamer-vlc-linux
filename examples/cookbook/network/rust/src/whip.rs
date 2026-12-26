//! Forward an RTP stream (Opus, UDP) to a WHIP server, with webrtc-rs.
//!     whip RTP_PORT URL [TOKEN]
use std::{env, error::Error, sync::Arc};

use tokio::net::UdpSocket;
use webrtc::api::media_engine::{MediaEngine, MIME_TYPE_OPUS};
use webrtc::api::{setting_engine::SettingEngine, APIBuilder};
use webrtc::peer_connection::configuration::RTCConfiguration;
use webrtc::peer_connection::sdp::session_description::RTCSessionDescription;
use webrtc::peer_connection::RTCPeerConnection;
use webrtc::rtp_transceiver::rtp_codec::RTCRtpCodecCapability;
use webrtc::track::track_local::{track_local_static_rtp::TrackLocalStaticRTP, TrackLocalWriter};

type Res<T> = Result<T, Box<dyn Error + Send + Sync>>;

// BOOK:whip
async fn publish(url: String, token: Option<String>)
                 -> Res<(RTCPeerConnection, Arc<TrackLocalStaticRTP>)> {
    let (mut media, mut setting) = (MediaEngine::default(), SettingEngine::default());
    media.register_default_codecs()?;
    setting.set_include_loopback_candidate(true); // local tests
    let api = APIBuilder::new().with_media_engine(media).with_setting_engine(setting).build();
    let pc = api.new_peer_connection(RTCConfiguration::default()).await?; // no STUN server
    let opus = RTCRtpCodecCapability {
        mime_type: MIME_TYPE_OPUS.into(), clock_rate: 48000, channels: 2, ..Default::default()
    };
    let track = Arc::new(TrackLocalStaticRTP::new(opus, "audio".into(), "cookbook".into()));
    pc.add_track(track.clone()).await?;
    pc.on_peer_connection_state_change(Box::new(|s| {
        eprintln!("connection: {s}");
        Box::pin(async {})
    }));
    let mut gathered = pc.gathering_complete_promise().await;
    pc.set_local_description(pc.create_offer(None).await?).await?;
    let _ = gathered.recv().await;
    let offer = pc.local_description().await.ok_or("no description")?.sdp;
    // ureq blocks: spawn_blocking keeps the threads of Tokio free for ICE.
    let answer = tokio::task::spawn_blocking(move || -> Res<String> {
        let mut r = ureq::post(&url).set("Content-Type", "application/sdp");
        if let Some(t) = token {
            r = r.set("Authorization", &format!("Bearer {t}"));
        }
        Ok(r.send_string(&offer)?.into_string()?)
    }).await??;
    pc.set_remote_description(RTCSessionDescription::answer(answer)?).await?;
    Ok((pc, track))
}
// BOOK:end

#[tokio::main]
async fn main() -> Res<()> {
    let mut a = env::args().skip(1);
    let (Some(port), Some(url)) = (a.next(), a.next()) else {
        return Err("usage: whip RTP_PORT URL [TOKEN]".into());
    };
    let socket = UdpSocket::bind(format!("127.0.0.1:{port}")).await?;
    let (pc, track) = publish(url, a.next()).await?;
    let mut b = [0; 1500];
    loop {
        tokio::select! {
            r = socket.recv(&mut b) => { let _ = track.write(&b[..r?]).await; }
            _ = tokio::signal::ctrl_c() => break,
        }
    }
    Ok(pc.close().await?)
}
