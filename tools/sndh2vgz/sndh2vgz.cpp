// An Atari ST tune (.sndh) to a .vgz a subtune, for the cart's music player. The 68000 and its timers run here, in AtariAudio (Arnaud Carre, MIT), and what
// reaches the YM2149 is written down with its time, as a VGM. VGM's time is 1/44100 s and AtariAudio runs at that rate, so a write is where a timer's tick put
// it, to 23 us.
//   sndh2vgz FILE|FOLDER ...		or drop them on the .exe; README.md
#include <windows.h>
#include <tlhelp32.h>
#include <conio.h>
#include <fcntl.h>
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <filesystem>
#include <string>
#include <vector>
#include "zlib.h"
#define private public			// the DMA sound's level, the exit code of the last call and the samples between two have no other door
#define protected public
#include "AtariAudio.h"
#undef private
#undef protected
#include "external/ice_24.h"
namespace fs = std::filesystem; typedef std::vector<uint8_t> bytes;
static bytes v; static uint32_t now, done, late; static int sh[14];	// the file; samples passed and written; the chip's registers
static struct { int val[14]; uint16_t set; } p;				// the player call's writes: their order is free, so each register once
static void put(int a, int b, int c)
{
	for (uint32_t n = now + late - done; n;) { uint32_t k = n > 65535 ? 65535 : n; if (k <= 16) v.push_back(0x6F + k); else v.push_back(0x61), v.push_back(k), v.push_back(k >> 8); n -= k; }
	done = now + late; v.push_back(a), v.push_back(b), v.push_back(c);
}
static void reg(int r, int d) { if (sh[r] != d || r == 13) put(0xA0, r, sh[r] = d); }	// (13 starts the envelope again whatever is in it)
static void flush(void)
{
	for (int r = 0; r < 14; r++) if (p.set >> r & 1) reg(r, p.val[r]);
	p.set = 0;
}
void ymHook(int r, int d, bool irq)		// from Ym2149c::WriteReg, the value masked
{
	if (!irq) { p.val[r] = d, p.set |= 1 << r; return; }
	flush(), late = 1;				// (a timer's comes after this sample)
	if (r == 0x1E) put(0xA0, r, d);		// voices whose tone starts again ("sync square"): ours, a number no AY8910 has, so other players pass over it
	else reg(r, d);
}
static void le32(uint32_t at, uint32_t x) { for (int i = 0; i < 4; i++) v[at + i] = x >> i * 8; }
static std::wstring text(const char *s)		// the ST's letters: up to $AF code page 437's but for the German one at $9E, where that has the peseta
{
	std::wstring w(strlen(s), 0); MultiByteToWideChar(437, 0, s, w.size(), &w[0], w.size()); for (auto &c : w) if (c == 0x20A7) c = 0xDF; return w;
}
static bool say(const fs::path &f, const wchar_t *what) { wprintf(L"%s: %s\n", f.c_str(), what); return false; }
static bool save(const fs::path &out)		// v packed, as gzip -9 does it, to a new file ("x")
{
	z_stream z = {}; deflateInit2(&z, 9, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY); bytes o(deflateBound(&z, v.size()));
	z.next_in = &v[0], z.avail_in = v.size(), z.next_out = &o[0], z.avail_out = o.size(), deflate(&z, Z_FINISH), deflateEnd(&z);
	FILE *f = _wfopen(out.c_str(), L"wbx"); if (!f) return say(out, L"can't be written");
	bool ok = fwrite(&o[0], 1, z.total_out, f) == z.total_out; ok &= !fclose(f);
	if (!ok) return _wremove(out.c_str()), say(out, L"can't be written, is the disk full?");
	wprintf(L"%s  %u:%02u, %.1fK\n", out.c_str(), now / 44100 / 60, now / 44100 % 60, z.total_out / 1024.0); return true;
}
static bool convert(const fs::path &in)		// false: not every subtune has its file
{
	bytes d(4 << 20); FILE *f = _wfopen(in.c_str(), L"rb"); if (!f) return say(in, L"can't be read");	// (4 MB: the ST's memory)
	uint32_t n = fread(&d[0], 1, d.size(), f), pk = ice_24_packedsize(&d[0]); fclose(f); bool all = true;
	if (ice_24_header(&d[0]) && (pk - 1 >= n || !d[pk - 1])) return say(in, L"packed, and cut or spoiled");	// (read from its end, where a 0 would hold the unpacker for ever)
	for (int s = 1, songs = 1; s <= songs; s++) {
		SndhRenderer *R = SndhRenderer::Create(&d[0], n, 44100); if (!R) return say(in, L"not an SNDH tune");
		auto &si = R->m_songInfo; songs = si.subsongCount; auto &m = R->m_atariMachine; auto &dac = m.m_steDac;
		std::wstring t = text(si.musicName), name = t, e, k = std::to_wstring(s);
		for (auto &ch : name) if (ch < 32 || wcschr(L"<>:\"/\\|?*", ch)) ch = '_';
		name.resize(name.find_last_not_of(L" .") + 1); if (name.empty()) name = in.stem();
		if (songs > 1) name += (s < 10 ? L" 0" : L" ") + k, t += L" (" + k + L"/" + std::to_wstring(songs) + L")";
		fs::path out = in.parent_path() / (name + L".vgz"); if (!_waccess(out.c_str(), 0)) { all = say(out, L"there already, left as it is"); AtariAudioRenderer::Destroy(R); continue; }
		for (int &r : sh) r = -1;
		v.assign(0x100, 0), now = done = late = p.set = 0;
		// the texts before the writes: behind them the cart would have to unpack the whole tune, up to 2 s, before it starts
		for (char c : std::string("Gd3 \0\1\0\0\0\0\0\0", 12)) v.push_back(c);
		for (auto &x : { t, e, e, e, std::wstring(L"Atari ST"), e, text(si.musicAuthor), e, text(si.year), e, e }) for (const wchar_t *c = x.c_str();; c++) { v.push_back(*c), v.push_back(*c >> 8); if (!*c) break; }
		const uint32_t data = v.size(); le32(0x108, data - 0x10C);
		uint32_t len = R->GetSubsongDurationSample(s), dma = 0; if (!len) len = 180 * 44100;	// (no length known)
		int lv = 0, sum = 0, last = 0x80, stuck = 0; bool ok = R->m_samplePerTick && R->InitSubSong(s, true); flush();	// (a rate over 44100 has no sample a call: it would never pass one)
		for (; now < len && ok; now++) {
			int16_t o; R->AudioRender(&o, 1); ok = R->m_subsongInit;		// (the call's writes, then this sample, then the timers')
			if (!m.m_exitCode) m.m_exitCode = 2, ok = ++stuck < 50;			// a timer's code cut off after a field (its 2: it came back): once may pass, 50 times it never will
			flush(), late = 1;
			// the STE's DMA sound, as the YM2612's DAC: at 6 and 12.5 kHz each sample at its time; at 25 and 50 kHz the mean of three of ours, 14,700 a second,
			// a little under the cart's line rate
			lv = dac.m_currentDacLevel; sum += lv; int slow = (dac.m_regs[0x21] & 3) < 2; dma |= dac.m_regs[1] & 1;
			if (slow || now % 3 == 2) { int q = 128 + ((slow ? lv : sum / 3) + 128 >> 8); q = q < 0 ? 0 : q > 255 ? 255 : q; if (dma && q != last) put(0x52, 0x2A, last = q); }
			if (now % 3 == 2) sum = 0;
			late = 0;
		}
		if (!ok) all = say(in, songs > 1 ? (L"subtune " + k + L" can't be run").c_str() : L"can't be run");
		else {
			put(0x66, 0, 0); v.resize(v.size() - 2);
			memcpy(&v[0], "Vgm ", 4), le32(4, v.size() - 4), le32(8, 0x161), le32(0x14, 0x100 - 0x14), le32(0x18, now), le32(0x24, 50), le32(0x34, data - 0x34);
			le32(0x74, 2000000), v[0x78] = 0x10; if (dma) le32(0x2C, 7670454);
			all &= save(out);
		}
		AtariAudioRenderer::Destroy(R);
	}
	return all;
}
static bool guarded(const fs::path &in)		// a spoiled tune can lead AtariAudio out of its memory or to a division by 0: the end of that tune, not of the run
{
	__try { return convert(in); } __except (EXCEPTION_EXECUTE_HANDLER) { return say(in, L"can't be run"); }
}
static bool dropped(void)			// started by the Explorer, so the window closes with us: this process's entry, then its parent's
{
	HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); PROCESSENTRY32W e = { sizeof e }; DWORD id = GetCurrentProcessId();
	for (int i = 0; i < 2; i++, id = e.th32ParentProcessID) for (BOOL k = Process32FirstW(h, &e); k && e.th32ProcessID != id; k = Process32NextW(h, &e)) ;
	return !_wcsicmp(e.szExeFile, L"explorer.exe");
}
int wmain(int c, wchar_t **a)
{
	_setmode(_fileno(stdout), _O_U8TEXT); bool ok = c > 1;		// (any letter: in a window as it is, in a pipe or file as UTF-8)
	if (!ok) wprintf(L"Drop .sndh files, or a folder of them, on this program, or name them after it.\nA .vgz for each subtune comes beside its .sndh.\n");
	for (int i = 1; i < c; i++) try {
		if (!fs::is_directory(a[i])) { ok &= guarded(a[i]); continue; }
		int n = 0; for (auto &e : fs::recursive_directory_iterator(a[i], fs::directory_options::skip_permission_denied)) {
			std::wstring x = e.path().extension(); if (!_wcsicmp(x.c_str(), L".sndh") || !_wcsicmp(x.c_str(), L".snd")) n++, ok &= guarded(e.path());
		}
		if (!n) ok = say(a[i], L"no .sndh in it");
	} catch (fs::filesystem_error &) { ok = say(a[i], L"can't be read"); }
	if (dropped()) wprintf(L"\nPress a key to close this window."), _getwch();
	return !ok;
}
