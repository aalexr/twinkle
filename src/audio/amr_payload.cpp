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

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include "amr_payload.h"

// Speech bits per frame type, from RFC 4867 / 3GPP TS 26.101 and
// TS 26.201. Entries of -1 are reserved frame types. NO_DATA (15) and
// AMR-WB SPEECH_LOST (14) carry no speech bits.
static const int amr_nb_frame_bits_table[16] = {
	95, 103, 118, 134, 148, 159, 204, 244,	// modes 0-7
	39,					// SID
	-1, -1, -1, -1, -1, -1,			// reserved / not used
	0					// NO_DATA
};

static const int amr_wb_frame_bits_table[16] = {
	132, 177, 253, 285, 317, 365, 397, 461, 477,	// modes 0-8
	40,						// SID
	-1, -1, -1, -1,					// reserved
	0,						// SPEECH_LOST
	0						// NO_DATA
};

int amr_frame_bits(bool wideband, int ft) {
	if (ft < 0 || ft > 15) return -1;
	return wideband ? amr_wb_frame_bits_table[ft] : amr_nb_frame_bits_table[ft];
}

int amr_frame_bytes(bool wideband, int ft) {
	int bits = amr_frame_bits(wideband, ft);
	if (bits < 0) return -1;
	return (bits + 7) / 8;
}

//////////////////////////////////////////
// Bit access, most significant bit first
//////////////////////////////////////////

namespace {

class t_bit_writer {
private:
	uint8_t	*_buf;
	size_t	_pos;	// in bits
public:
	t_bit_writer(uint8_t *buf) : _buf(buf), _pos(0) {}

	void put(unsigned value, int nbits) {
		for (int i = nbits - 1; i >= 0; i--) {
			put_bit((value >> i) & 1);
		}
	}

	void put_bit(unsigned bit) {
		uint8_t mask = 0x80 >> (_pos & 7);
		if (bit) {
			_buf[_pos >> 3] |= mask;
		} else {
			_buf[_pos >> 3] &= ~mask;
		}
		_pos++;
	}

	// Copy nbits bits from src, starting at its first bit
	void put_bits(const uint8_t *src, int nbits) {
		for (int i = 0; i < nbits; i++) {
			put_bit((src[i >> 3] >> (7 - (i & 7))) & 1);
		}
	}

	size_t bytes(void) const { return (_pos + 7) / 8; }
};

class t_bit_reader {
private:
	const uint8_t	*_buf;
	size_t		_len;	// in bits
	size_t		_pos;	// in bits
public:
	t_bit_reader(const uint8_t *buf, size_t len) :
		_buf(buf), _len(len * 8), _pos(0) {}

	size_t left(void) const { return _len - _pos; }

	// Caller must check left() first
	unsigned get(int nbits) {
		unsigned v = 0;
		for (int i = 0; i < nbits; i++) {
			v = (v << 1) | get_bit();
		}
		return v;
	}

	unsigned get_bit(void) {
		unsigned bit = (_buf[_pos >> 3] >> (7 - (_pos & 7))) & 1;
		_pos++;
		return bit;
	}
};

} // namespace

//////////////////////////////////////////
// Packing
//////////////////////////////////////////

size_t amr_pack(bool wideband, bool octet_aligned, uint8_t cmr,
		const uint8_t *frame, size_t frame_len,
		uint8_t *payload, size_t payload_size)
{
	if (frame_len < 1) return 0;

	int ft = (frame[0] >> 3) & 0x0f;
	int q = (frame[0] >> 2) & 1;
	int nbits = amr_frame_bits(wideband, ft);
	if (nbits < 0) return 0;
	int nbytes = (nbits + 7) / 8;
	if (frame_len < static_cast<size_t>(1 + nbytes)) return 0;

	if (octet_aligned) {
		// CMR(4) reserved(4) | F(1) FT(4) Q(1) P(2) | speech octets
		size_t len = 2 + nbytes;
		if (payload_size < len) return 0;

		payload[0] = static_cast<uint8_t>((cmr & 0x0f) << 4);
		payload[1] = AMR_STORAGE_HEADER(ft, q);	// F=0: last frame
		memcpy(payload + 2, frame + 1, nbytes);
		return len;
	}

	// CMR(4) | F(1) FT(4) Q(1) | speech bits | padding to an octet
	size_t len = (4 + 6 + nbits + 7) / 8;
	if (payload_size < len) return 0;

	memset(payload, 0, len);
	t_bit_writer w(payload);
	w.put(cmr & 0x0f, 4);
	w.put(0, 1);		// F=0: last frame
	w.put(ft, 4);
	w.put(q, 1);
	w.put_bits(frame + 1, nbits);

	return w.bytes();
}

//////////////////////////////////////////
// Unpacking
//////////////////////////////////////////

static int amr_unpack_octet_aligned(bool wideband,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr)
{
	if (payload_len < 2) return -1;

	cmr = (payload[0] >> 4) & 0x0f;

	// The ToC: each entry has F=1 except the last.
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

static int amr_unpack_bandwidth_efficient(bool wideband,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr)
{
	t_bit_reader r(payload, payload_len);

	if (r.left() < 4) return -1;
	cmr = r.get(4);

	// The ToC: 6 bits per frame, F=1 on all but the last entry.
	int nframes = 0;
	for (;;) {
		if (r.left() < 6) return -1;
		nframes++;
		if (nframes > max_frames) return -1;

		unsigned f = r.get_bit();
		unsigned ft = r.get(4);
		unsigned q = r.get_bit();
		frames[(nframes - 1) * AMR_MAX_STORAGE_FRAME] = AMR_STORAGE_HEADER(ft, q);
		if (!f) break;
	}

	// The speech bits of each frame follow, without padding in between.
	for (int i = 0; i < nframes; i++) {
		uint8_t *frame = frames + i * AMR_MAX_STORAGE_FRAME;
		int ft = (frame[0] >> 3) & 0x0f;
		int nbits = amr_frame_bits(wideband, ft);
		if (nbits < 0) return -1;
		if (r.left() < static_cast<size_t>(nbits)) return -1;

		memset(frame + 1, 0, (nbits + 7) / 8);
		t_bit_writer w(frame + 1);
		for (int b = 0; b < nbits; b++) {
			w.put_bit(r.get_bit());
		}
	}

	// What is left is padding (up to 7 bits). Some senders pad more;
	// accept that.
	return nframes;
}

int amr_unpack(bool wideband, bool octet_aligned,
		const uint8_t *payload, size_t payload_len,
		uint8_t *frames, int max_frames, uint8_t &cmr)
{
	if (octet_aligned) {
		return amr_unpack_octet_aligned(wideband, payload, payload_len,
				frames, max_frames, cmr);
	}
	return amr_unpack_bandwidth_efficient(wideband, payload, payload_len,
			frames, max_frames, cmr);
}

//////////////////////////////////////////
// class t_amr_mode_control
//////////////////////////////////////////

t_amr_mode_control::t_amr_mode_control(bool wideband, const t_amr_params &params) :
	_wideband(wideband),
	_params(params),
	_mode(-1),
	_since_change(0)
{
	_allowed = params.mode_set & amr_all_modes(wideband);
	if (_allowed == 0) _allowed = amr_all_modes(wideband);

	int top = amr_max_mode(wideband);
	if (params.max_mode >= 0 && params.max_mode < top) {
		top = params.max_mode;
	}
	_highest = allowed_mode(top);
}

int t_amr_mode_control::allowed_mode(int m) const {
	for (int x = m; x >= 0; x--) {
		if (_allowed & (1u << x)) return x;
	}
	for (int x = 0; x <= amr_max_mode(_wideband); x++) {
		if (_allowed & (1u << x)) return x;
	}
	return 0; // not reached: _allowed is never 0
}

int t_amr_mode_control::next_mode(int cmr) {
	// CMR 15 (or any non-speech value) means no request: use the
	// highest mode we may use.
	int target = _highest;
	if (cmr >= 0 && cmr <= amr_max_mode(_wideband) && cmr < target) {
		target = cmr;
	}
	target = allowed_mode(target);

	if (_mode < 0) {
		_mode = target;
		_since_change = 0;
		return _mode;
	}

	_since_change++;
	if (target == _mode) return _mode;
	if (_params.mode_change_period > 1 &&
	    _since_change < _params.mode_change_period)
	{
		return _mode;
	}

	int mode = target;
	if (_params.mode_change_neighbor) {
		// One step towards the target, to the next mode in the mode set
		int step = (target > _mode) ? 1 : -1;
		for (mode = _mode + step; mode != target; mode += step) {
			if (_allowed & (1u << mode)) break;
		}
	}

	_mode = mode;
	_since_change = 0;
	return _mode;
}

//////////////////////////////////////////
// SDP format parameters
//////////////////////////////////////////

static std::string amr_trim_lower(const std::string &s) {
	std::string r;
	for (std::string::size_type i = 0; i < s.size(); i++) {
		unsigned char c = s[i];
		if (!isspace(c)) r += static_cast<char>(tolower(c));
	}
	return r;
}

t_amr_fmtp amr_parse_fmtp(const std::string &fmtp, bool wideband) {
	t_amr_fmtp result;

	std::string::size_type start = 0;
	while (start <= fmtp.size()) {
		std::string::size_type end = fmtp.find(';', start);
		if (end == std::string::npos) end = fmtp.size();
		std::string param = amr_trim_lower(fmtp.substr(start, end - start));
		start = end + 1;

		std::string::size_type eq = param.find('=');
		if (eq == std::string::npos) continue;
		std::string name = param.substr(0, eq);
		std::string value = param.substr(eq + 1);
		int ival = atoi(value.c_str());

		if (name == "octet-align") {
			result.octet_align = (ival == 1);
		} else if (name == "mode-set") {
			std::string::size_type p = 0;
			while (p <= value.size()) {
				std::string::size_type q = value.find(',', p);
				if (q == std::string::npos) q = value.size();
				std::string m = value.substr(p, q - p);
				p = q + 1;
				if (m.empty()) continue;
				int mode = atoi(m.c_str());
				if (mode >= 0 && mode <= amr_max_mode(wideband)) {
					result.mode_set |= 1u << mode;
				}
			}
		} else if (name == "mode-change-period") {
			if (ival > 0) result.mode_change_period = ival;
		} else if (name == "mode-change-capability") {
			if (ival > 0) result.mode_change_capability = ival;
		} else if (name == "mode-change-neighbor") {
			result.mode_change_neighbor = (ival == 1);
		} else if (name == "max-red") {
			if (ival >= 0) result.max_red = ival;
		} else if (name == "crc" || name == "robust-sorting" ||
		           name == "interleaving")
		{
			if (ival != 0) result.unsupported = true;
		} else if (name == "channels") {
			if (ival > 1) result.unsupported = true;
		}
	}

	return result;
}

std::string amr_format_fmtp(const t_amr_fmtp &fmtp, bool wideband) {
	std::ostringstream s;
	bool first = true;

	if (fmtp.octet_align) {
		s << "octet-align=1";
		first = false;
	}

	unsigned set = fmtp.mode_set & amr_all_modes(wideband);
	if (set) {
		if (!first) s << ';';
		s << "mode-set=";
		bool first_mode = true;
		for (int m = 0; m <= amr_max_mode(wideband); m++) {
			if (!(set & (1u << m))) continue;
			if (!first_mode) s << ',';
			s << m;
			first_mode = false;
		}
		first = false;
	}

	if (fmtp.mode_change_period) {
		if (!first) s << ';';
		s << "mode-change-period=" << fmtp.mode_change_period;
		first = false;
	}

	if (fmtp.mode_change_capability) {
		if (!first) s << ';';
		s << "mode-change-capability=" << fmtp.mode_change_capability;
		first = false;
	}

	if (fmtp.mode_change_neighbor) {
		if (!first) s << ';';
		s << "mode-change-neighbor=1";
		first = false;
	}

	if (fmtp.max_red >= 0) {
		if (!first) s << ';';
		s << "max-red=" << fmtp.max_red;
	}

	return s.str();
}
