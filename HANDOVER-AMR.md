# Handover: AMR-WB / AMR-NB support for Twinkle

Goal: add AMR-WB (and AMR-NB) to Twinkle so it can talk to the user's own
fork of sysmocom's Asterisk, which bridges to an IMS/VoLTE core. With AMR on
the Twinkle side, Asterisk can pass the audio through to IMS without
transcoding (end-to-end HD voice).

## Current state (as of 2026-12-06)

- Repo: upstream Twinkle master, HEAD `3aa980b`.
- **The base build works and is installed** to `/usr` (`/usr/bin/twinkle`,
  GUI; `build/src/twinkle-console`). Build dir: `build/`.
- CMake options used: `Release`, `WITH_QT5=ON`, `WITH_DBUS=ON`, `WITH_ALSA=ON`,
  `WITH_ZRTP=On`, `WITH_SPEEX=On`, `WITH_G729=On`, `WITH_GSM=On`,
  `WITH_ILBC=Off`, `WITH_DIAMONDCARD=ON`. iLBC was left off; it was not
  investigated why.
- **Uncommitted local fix (keep it):** `src/parser/scanner.lxx` and
  `src/sdp/sdp_scanner.lxx` add a `%top{ #define YY_C_BUFFER_STATE_TAG
  yy_buffer_state }` block. flex >= 2.7 renames the C++ buffer struct, and
  without this the build breaks. It's a candidate for an upstream PR.
- No AMR code has been written yet.

### Dependencies on this machine (Arch/CachyOS)

- Official repos: `cmake qt5-base qt5-tools qt5-declarative qt5-quickcontrols2
  bcg729 libilbc speex gsm alsa-lib libsndfile libxml2 file readline bison flex`
- AUR (built with makepkg, PKGBUILDs reviewed, sources are GNU and upstream
  GitHub): `ucommon ccrtp libzrtpcpp`. ccrtp needs GPG key
  `5CF995AAD5CC1E4079F76C38B1732A9CB37C87BA`.
- For AMR: `opencore-amr` is installed. **`vo-amrwbenc` still needs
  installing.** opencore-amr only encodes NB, so the WB encoder comes from
  vo-amrwbenc.

### Rebuild on a new machine

```bash
sudo pacman -S --needed cmake qt5-base qt5-tools qt5-declarative qt5-quickcontrols2 bcg729 libilbc speex gsm opencore-amr vo-amrwbenc
paru -S ucommon ccrtp libzrtpcpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DWITH_ZRTP=On -DWITH_SPEEX=On -DWITH_G729=On -DWITH_GSM=On
cmake --build build -j"$(nproc)"
```

## Plan

1. **Build option:** add `-DWITH_AMR=On` to `CMakeLists.txt`, modelled on
   `WITH_G729`/`WITH_SPEEX`. Add `find_package` modules in `cmake/` for
   opencore-amrnb, opencore-amrwb and vo-amrwbenc, and a `HAVE_AMR` define in
   `twinkle_config.h.in`.
2. **Codec enum and metadata:** add `CODEC_AMR_NB` and `CODEC_AMR_WB` in
   `src/audio/audio_codecs.h`, with names, sample rates (8k/16k) and frame size
   (20 ms) in `audio_codecs.cpp`.
3. **Encoder/decoder classes** in `src/audio/audio_encoder.{h,cpp}` and
   `audio_decoder.{h,cpp}`. The 16 kHz path already exists (G.722, Speex WB),
   so follow those.
4. **RTP payload (RFC 4867)** is the hardest part:
   - Support both bandwidth-efficient mode (the IMS default, no `octet-align`
     in SDP) and octet-aligned mode (`octet-align=1`).
   - Handle the CMR, the ToC, and SID/NO_DATA frames.
   - Keep to one frame per packet at first (ptime 20).
5. **SDP negotiation** in `src/sdp/sdp.cpp` and `src/session.cpp`. Dynamic
   payload types; `a=rtpmap:<pt> AMR-WB/16000/1` and `AMR/8000/1`. Parse and
   respect `octet-align`, `mode-set`, `mode-change-capability`,
   `mode-change-period`, `mode-change-neighbor` and `max-red`. Answer in the
   same mode as the offer. Encode only modes in `mode-set`, or IMS may drop
   the stream.
6. **User profile and GUI:** codec entries in `src/user.cpp`, `src/userintf.cpp`
   and `src/gui/userprofileform.cpp` (codec list and preferences). Add
   settings for preferred mode and bitrate (WB: 6.6 to 23.85 kbit/s), and a
   default packing mode.
7. **Testing:**
   - Get a pcap of a real IMS call through the Asterisk fork, with SDP
     offer/answer and RTP, as the reference for fmtp and packing.
   - Wireshark can decode AMR RTP: set the AMR dissector to the right
     packing mode and the dynamic payload type.
   - Test Twinkle to Twinkle first, then Twinkle to Asterisk to IMS.

## Things to check on the Asterisk side

- Stock Asterisk has no AMR support. Passthrough still needs a format module
  that understands the AMR SDP attributes. Check whether the sysmocom fork
  includes one; if not, it needs adding before Twinkle's AMR is useful.
- Check what fmtp the fork offers and answers, and whether it rewrites
  `mode-set` or `octet-align` between the SIP leg and the IMS leg.

## Notes

- Patents/licensing: AMR-WB was covered by a patent pool. Many of those
  patents have probably expired, but this hasn't been confirmed. Fine for
  personal use; it matters if this goes upstream or into distributions.
- Twinkle has no Opus; that's a separate, possibly useful later addition.
