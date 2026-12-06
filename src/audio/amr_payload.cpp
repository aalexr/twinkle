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

#include <cstring>
#include "amr_payload.h"

// Speech octets per frame type, from RFC 4867 / 3GPP TS 26.101 and
// TS 26.201. Entries of -1 are reserved frame types. NO_DATA (15) and
// AMR-WB SPEECH_LOST (14) carry no speech bits.
static const int amr_nb_frame_bytes[16] = {
	12, 13, 15, 17, 19, 20, 26, 31,	// modes 0-7
	5,				// SID
	-1, -1, -1, -1, -1, -1,		// reserved / not used
	0				// NO_DATA
};

static const int amr_wb_frame_bytes[16] = {
	17, 23, 32, 36, 40, 46, 50, 58, 60,	// modes 0-8
	5,					// SID
	-1, -1, -1, -1,				// reserved
	0,					// SPEECH_LOST
	0					// NO_DATA
};

int amr_frame_bytes(bool wideband, int ft) {
	if (ft < 0 || ft > 15) return -1;
	return wideband ? amr_wb_frame_bytes[ft] : amr_nb_frame_bytes[ft];
}

size_t amr_pack_octet_aligned(bool wideband, uint8_t cmr,
		const uint8_t *frame, size_t frame_len,
		uint8_t *payload, size_t payload_size)
{
	if (frame_len < 1) return 0;

	int ft = (frame[0] >> 3) & 0x0f;
	int nbytes = amr_frame_bytes(wideband, ft);
	if (nbytes < 0 || frame_len < static_cast<size_t>(1 + nbytes)) return 0;

	size_t len = 2 + nbytes; // CMR + ToC + speech
	if (payload_size < len) return 0;

	// CMR octet: CMR(4) | reserved(4)
	payload[0] = static_cast<uint8_t>((cmr & 0x0f) << 4);
	// ToC octet: F(1)=0 (last frame) | FT(4) | Q(1) | padding(2)
	// This has the same layout as the storage header.
	payload[1] = frame[0] & 0x7c;
	memcpy(payload + 2, frame + 1, nbytes);

	return len;
}

int amr_unpack_octet_aligned(bool wideband,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr)
{
	if (payload_len < 2) return -1;

	cmr = (payload[0] >> 4) & 0x0f;

	// Count the ToC entries. Each has F=1 except the last.
	size_t pos = 1;
	int nframes = 0;
	for (;;) {
		if (pos >= payload_len) return -1;
		nframes++;
		if (nframes > max_frames) return -1;
		if ((payload[pos++] & 0x80) == 0) break;
	}

	// The speech data for each frame follows the ToC, in the same order.
	size_t toc = 1;
	for (int i = 0; i < nframes; i++, toc++) {
		int ft = (payload[toc] >> 3) & 0x0f;
		int nbytes = amr_frame_bytes(wideband, ft);
		if (nbytes < 0) return -1;
		if (pos + nbytes > payload_len) return -1;

		uint8_t *f = frames + i * AMR_MAX_STORAGE_FRAME;
		f[0] = payload[toc] & 0x7c;
		memcpy(f + 1, payload + pos, nbytes);
		pos += nbytes;
	}

	return nframes;
}
