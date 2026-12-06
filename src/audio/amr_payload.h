/*
    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

// RTP payload format for AMR-NB and AMR-WB (RFC 4867)
//
// The AMR libraries (opencore-amr, vo-amrwbenc) work on frames in
// "storage format" (RFC 4867 section 5): one header byte
// (0 | FT(4) | Q | 0 0) followed by the speech bits, padded to a whole
// number of octets. The functions here convert between storage frames
// and RTP payloads, in bandwidth-efficient mode (section 4.3, the
// default and what IMS uses) or octet-aligned mode (section 4.4).
//
// Not supported: CRC, robust sorting, interleaving and redundancy.
// Payloads negotiated with any of those are always octet-aligned and
// are rejected by the SDP negotiation.

#ifndef _AMR_PAYLOAD_H
#define _AMR_PAYLOAD_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

// Samples per 20 ms frame
#define AMR_NB_FRAME_SAMPLES	160
#define AMR_WB_FRAME_SAMPLES	320

// Frame duration (ms)
#define AMR_FRAME_MS		20

// Highest speech mode
#define AMR_NB_MAX_MODE		7	// 12.2 kbit/s
#define AMR_WB_MAX_MODE		8	// 23.85 kbit/s

// Frame types
#define AMR_NB_FT_SID		8
#define AMR_WB_FT_SID		9
#define AMR_WB_FT_SPEECH_LOST	14
#define AMR_FT_NO_DATA		15

// CMR value meaning "no mode request"
#define AMR_CMR_NONE		15

// Largest storage frame: header byte + 60 bytes (AMR-WB 23.85 kbit/s)
#define AMR_MAX_STORAGE_FRAME	61

// Build a storage-format header byte
#define AMR_STORAGE_HEADER(ft, q) \
	(static_cast<uint8_t>((((ft) & 0x0f) << 3) | ((q) ? 0x04 : 0)))

// Number of speech bits in a frame of frame type ft.
// Returns -1 if ft is not valid for the codec.
int amr_frame_bits(bool wideband, int ft);

// Number of speech octets (excluding the header) in a storage frame of
// frame type ft. Returns -1 if ft is not valid for the codec.
int amr_frame_bytes(bool wideband, int ft);

// Highest speech mode of the codec
inline int amr_max_mode(bool wideband) {
	return wideband ? AMR_WB_MAX_MODE : AMR_NB_MAX_MODE;
}

// Bit mask of all speech modes of the codec
inline unsigned amr_all_modes(bool wideband) {
	return (1u << (amr_max_mode(wideband) + 1)) - 1;
}

// Build an RTP payload holding a single storage frame.
// Returns the payload length, or 0 if the frame is invalid or the
// payload buffer is too small.
size_t amr_pack(bool wideband, bool octet_aligned, uint8_t cmr,
		const uint8_t *frame, size_t frame_len,
		uint8_t *payload, size_t payload_size);

// Split an RTP payload into storage frames.
// Frame i is written to frames + i * AMR_MAX_STORAGE_FRAME.
// cmr is set to the codec mode request in the payload.
// Returns the number of frames, or -1 if the payload is malformed or
// holds more than max_frames frames.
int amr_unpack(bool wideband, bool octet_aligned,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr);

// Negotiated AMR session parameters (RFC 4867 section 8.1)
struct t_amr_params {
	bool		octet_aligned;
	// Allowed speech modes as a bit mask (bit n = mode n).
	// 0 means all modes are allowed.
	unsigned	mode_set;
	// Mode changes must be at least this many frames apart (1 or 2)
	unsigned	mode_change_period;
	// Change only to a neighbouring mode in the mode set
	bool		mode_change_neighbor;
	// Highest mode to start with and to switch up to. -1 means the
	// highest mode in the mode set.
	int		max_mode;

	t_amr_params() :
		octet_aligned(false),
		mode_set(0),
		mode_change_period(1),
		mode_change_neighbor(false),
		max_mode(-1)
	{}
};

// AMR format parameters of an SDP fmtp attribute (RFC 4867 section 8.1)
struct t_amr_fmtp {
	bool		octet_align;
	unsigned	mode_set;		// bit mask, 0 = not present
	unsigned	mode_change_period;	// 0 = not present
	unsigned	mode_change_capability;	// 0 = not present
	bool		mode_change_neighbor;
	int		max_red;		// -1 = not present
	// Set if the parameters ask for something we do not support:
	// CRC, robust sorting, interleaving or more than one channel.
	bool		unsupported;

	t_amr_fmtp() :
		octet_align(false),
		mode_set(0),
		mode_change_period(0),
		mode_change_capability(0),
		mode_change_neighbor(false),
		max_red(-1),
		unsupported(false)
	{}
};

// Parse the format parameters of an AMR or AMR-WB fmtp attribute, e.g.
// "mode-set=0,1,2; mode-change-period=2; octet-align=1".
// Parameter names are case-insensitive and white space is ignored.
t_amr_fmtp amr_parse_fmtp(const std::string &fmtp, bool wideband);

// Format parameters as "name=value;name=value". Returns an empty string
// if there are none.
std::string amr_format_fmtp(const t_amr_fmtp &fmtp, bool wideband);

// Codec mode request received from the far end, passed from the
// decoder (playback thread) to the encoder (recording thread) of the
// same audio session.
class t_amr_cmr_link {
private:
	std::atomic<int>	_cmr;
public:
	t_amr_cmr_link() : _cmr(AMR_CMR_NONE) {}
	void set(int cmr) { _cmr.store(cmr, std::memory_order_relaxed); }
	int get(void) const { return _cmr.load(std::memory_order_relaxed); }
};

// Chooses the encoder mode frame by frame, following the far end's
// mode requests (CMR) within the negotiated parameters
// (RFC 4867 sections 4.3.1 and 8.1, 3GPP TS 26.114 section 5.2.1).
class t_amr_mode_control {
private:
	bool		_wideband;
	t_amr_params	_params;
	unsigned	_allowed;	// effective mode set (never 0)
	int		_highest;	// highest mode we may use
	int		_mode;		// mode of the last frame
	unsigned	_since_change;	// frames since the last mode change

	// Nearest allowed mode at or below m, else the lowest allowed mode
	int allowed_mode(int m) const;

public:
	t_amr_mode_control(bool wideband, const t_amr_params &params);

	// Mode to encode the next frame with. cmr is the last mode request
	// from the far end (AMR_CMR_NONE if none).
	int next_mode(int cmr);

	int get_highest_mode(void) const { return _highest; }
};

#endif
