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
// and RTP payloads.
//
// Only octet-aligned mode (RFC 4867 section 4.4) is implemented so far.

#ifndef _AMR_PAYLOAD_H
#define _AMR_PAYLOAD_H

#include <cstddef>
#include <cstdint>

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

// Number of speech octets (excluding the header) in a storage frame of
// frame type ft. Returns -1 if ft is not valid for the codec.
int amr_frame_bytes(bool wideband, int ft);

// Build an octet-aligned RTP payload holding a single storage frame.
// Returns the payload length, or 0 if the frame is invalid or the
// payload buffer is too small.
size_t amr_pack_octet_aligned(bool wideband, uint8_t cmr,
		const uint8_t *frame, size_t frame_len,
		uint8_t *payload, size_t payload_size);

// Split an octet-aligned RTP payload into storage frames.
// Frame i is written to frames + i * AMR_MAX_STORAGE_FRAME.
// cmr is set to the codec mode request in the payload.
// Returns the number of frames, or -1 if the payload is malformed or
// holds more than max_frames frames.
int amr_unpack_octet_aligned(bool wideband,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr);

#endif
