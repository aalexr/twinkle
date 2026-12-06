# Handover: AMR-WB / AMR-NB support for Twinkle

Goal: AMR-WB (and AMR-NB) in Twinkle, so it can talk to our vowifi-gateway
(the Asterisk fork in `~/asterisk`, branch `vowifi/20.7.0`), which bridges to
IMS/VoLTE/VoWiFi. With AMR-WB on the Twinkle side the gateway passes the
audio through to IMS without transcoding (end-to-end HD voice).

## Current state (as of 2026-12-06)

Branch `amr-wb`. All seven planned steps are implemented and tested
between two Twinkles, and in real calls through the vowifi-gateway (see
"Tested with the gateway" below).

| Commit | Content |
|---|---|
| `731c4e0` | flex >= 2.7 build fix (`YY_C_BUFFER_STATE_TAG`), upstream PR candidate |
| `ddf0315` | `WITH_AMR` build option, `cmake/FindAmr.cmake`, `HAVE_AMR` |
| `6488ceb` | `CODEC_AMR_NB` / `CODEC_AMR_WB` identifiers and metadata |
| `40ac9b4` | Encoder/decoder classes (opencore-amr, vo-amrwbenc) |
| `22a8284` | RFC 4867 bandwidth-efficient packing, CMR and mode control |
| `218d0f2` | SDP negotiation, profile settings, telephone-event/16000 |
| `9e4681a` | Profile GUI (AMR tab), build info |

### What is supported

- AMR-WB (`AMR-WB/16000`, default PT 106) and AMR-NB (`AMR/8000`, PT 107).
- Bandwidth-efficient mode (the default and what IMS uses) and octet-aligned
  mode. The answer always uses the mode of the offer.
- Parsed fmtp parameters: `octet-align`, `mode-set`, `mode-change-period`,
  `mode-change-capability`, `mode-change-neighbor`, `max-red`. Payload types
  that ask for `crc`, `robust-sorting`, `interleaving` or more than one
  channel are ignored during negotiation.
- Twinkle's own fmtp: `mode-change-capability=2;max-red=0`, plus
  `octet-align=1` and a `mode-set` limited to the configured maximum mode,
  when those are set.
- Mode control follows the far end's CMR within the mode-set, honouring
  mode-change-period and mode-change-neighbor, the same way as the gateway's
  `amr_next_mode`. The CMR in Twinkle's own packets is always 15 (no request).
- Received packets with several frames are decoded. Sent packets always carry
  one frame (ptime 20).
- Packet loss concealment through the decoder (`SPEECH_LOST` / `NO_DATA`).
- RFC 4733 DTMF: when a 16 kHz codec is offered Twinkle also offers
  `telephone-event/16000` (its PT is chosen from 100–127), and uses the
  telephone-event whose rate matches the negotiated codec.
- Profile settings (`amr_nb_payload_type`, `amr_wb_payload_type`,
  `amr_octet_align`, `amr_nb_max_mode`, `amr_wb_max_mode`), set in the GUI on
  the RTP audio → AMR tab. New profiles put `amr-wb` first in the codec list.
  Existing profiles must add `amr-wb` / `amr-nb` by hand.

### Not supported / known limits

- CRC, robust sorting, interleaving, redundancy (max-red > 0), multi-channel.
- No adaptive mode requests: Twinkle does not ask the far end to change mode.
- DTX is off in the encoder; received SID frames are decoded (comfort noise).
- The GUI AMR tab has not been checked visually.
- Unrelated pre-existing bug: the G.729 encoder constructor never sets
  `_codec` or `_max_payload_size`.

## Testing done

- Unit tests (kept outside the repo, built with ASan/UBSan):
  - storage/RTP round trip through the real codecs,
  - bandwidth-efficient packing compared byte for byte with the gateway's
    `codecs/codec_amr.c`, multi-frame BE and octet-aligned unpacking,
    malformed payloads,
  - mode control and fmtp parse/format.
- Twinkle to Twinkle over loopback (`twinkle-console`, ALSA `file` plugin
  feeding 440 Hz / 1000 Hz tones, paced by a PulseAudio null sink):
  - AMR-WB BE, AMR-NB BE, and AMR-WB octet-aligned with `mode-set=0,1,2`.
  - In each, both tones arrived clean in both directions, and DTMF `159#`
    arrived via telephone-event/16000 (WB) or /8000 (NB).
  - The recordings were short and faded out, but G.711 did the same in this
    setup, so that is the harness, not AMR.

## Using it with the vowifi-gateway

What the gateway does (`codecs/codec_amr.c`, `res/res_format_attr_amr.c`):
it defaults to bandwidth-efficient mode with `mode-change-capability=2` and
DTX, expects one frame per packet, follows the CMR it receives, and passes
AMR-WB through without transcoding.

Gateway endpoint for Twinkle (pjsip): `direct_media=no`, codec order
`amrwb, g722, ulaw, alaw, opus, amr`, `dtmf_mode=auto_info`.

Twinkle profile:

```
codecs=amr-wb,amr-nb,g722,g711a,g711u
amr_octet_align=no
sip_transport=tcp
```

Use TCP: IMS SDPs and headers can make SIP messages larger than a UDP
datagram should carry.

### Tested with the gateway (2026-12-06)

- Outgoing call from Twinkle to a mobile on IMS: the gateway answered
  AMR-WB (PT 106, `mode-change-capability=2;max-red=0`) first, and Twinkle
  used it.
- Incoming call from an iPhone on IMS: the gateway offered AMR-WB on PT 98
  (`mode-change-capability=2`). Twinkle answered `98 101` (AMR-WB,
  bandwidth-efficient, telephone-event/16000).
- Both calls sounded HD at both ends.
- Twinkle talks UDP to a proxy at 192.168.178.44:5060, which reaches
  Asterisk over TCP (port 5090). Large IMS messages have caused no trouble
  so far.
- "Audio rx: sound capture failed, Status: -1" appears at every hangup, for
  G.711 too: it is teardown noise, not an AMR problem.
- Pitfall: a profile created before AMR has no `amr-wb` in `codecs=`, and
  then the gateway picks G.711. Add it at the front of the list.

### Still open (optional)

1. Confirm the gateway does not transcode: during a call,
   `core show channel <name>` should show amrwb on both legs.
2. Capture a pcap on the gateway (SIP and RTP of both legs). In Wireshark,
   set the AMR dissector to bandwidth-efficient and register the dynamic PT
   (Decode As → RTP, then AMR-WB). Check the ToC frame types match the
   mode-set and the CMR the IMS side sends.
3. The gateway offered no `mode-set` towards Twinkle in these calls. Check
   whether a call where IMS restricts the mode-set passes it on.
4. DTMF to an IVR: check telephone-event/16000 reaches IMS, or that
   `auto_info` falls back to SIP INFO.

## Build

### Dependencies on this machine (Arch/CachyOS)

- Official repos: `cmake qt5-base qt5-tools qt5-declarative qt5-quickcontrols2
  bcg729 libilbc speex gsm alsa-lib libsndfile libxml2 file readline bison
  flex opencore-amr`
- AUR, built with `makepkg -si` (paru is not installed; PKGBUILDs reviewed):
  `ucommon ccrtp libzrtpcpp vo-amrwbenc`. ccrtp needs GPG key
  `5CF995AAD5CC1E4079F76C38B1732A9CB37C87BA`.
- opencore-amr provides the NB encoder/decoder and the WB decoder; the WB
  encoder comes from vo-amrwbenc.

### Build commands

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DWITH_ZRTP=On -DWITH_SPEEX=On -DWITH_G729=On -DWITH_GSM=On -DWITH_AMR=On
cmake --build build -j"$(nproc)"
sudo cmake --install build
```

The log file's "Built with support for:" line and the About dialog list
"AMR" among the built options.

## Notes

- Patents/licensing: AMR-WB was covered by a patent pool. Many of those
  patents have probably expired, but this hasn't been confirmed. Fine for
  personal use; it matters if this goes upstream or into distributions.
- Twinkle has no Opus; that's a separate, possibly useful later addition.
