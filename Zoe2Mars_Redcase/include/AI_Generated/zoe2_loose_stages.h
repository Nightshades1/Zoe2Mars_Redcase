// Zoe2Mars.exe (PC demo) - load whole stages from loose files instead of STAGE.DAT (Microsoft Detours)
//
// The stage loader is three functions driven by the stage-load actor (0x174BF0 / 0x174DE0 / 0x174D50):
//   StageLoad_Begin (0x1AB320)  (const char* stage) -> ctx        looks the stage up in the STAGE.DAT TOC, starts the reader
//   Stage_Dat_ParseDataConfig (0x1AA850) (ctx) -> busy           called every frame: reads sections, walks the files
//   StageLoad_End   (0x1AB5C0)  (ctx)                            stops the reader, frees the buffers
// When Tool\StageDec\stage\<stage>\data.cnf exists (relative to the exe folder), these hooks load the files listed there instead, doing per file exactly
// what the walker does (Data_Register + Stage_InitFile + 0x1AA2F0). Stages without a data.cnf still use STAGE.DAT.
//
// data.cnf (written by the extractor), files in the original archive order, under section headers:
//     .binary    BINARY   0x7F010000  skipped: the PC walker never loads the .bin
//     .nocache   NOCACHE  0x7F000001  stage data, freed when the next stage loads
//     .cache     CACHE    0x7F000002  same as NOCACHE on PC
//     .resident  RESIDENT 0x7F000003  kept across stage loads
//     .sound     SOUND    0x7F000010  see below
//
// Sound: the PC version never reads the .sdx data. The stage asks for its sound pack by section tag (0x7F000010 or a
// BLOCK tag 0x7F0001nn inside the sound section); 0x1AB640 turns the tag into a STAGE.DAT sector, and the Wwise
// driver (0x12A330) looks that sector up in a fixed table (set up at 0x12917D) and loads bank "us%08x" (the first
// sector of its group).

#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef ZOE2_IS_DEMO
#define ZOE2_IS_DEMO (Mod::Is_Demo)
#endif

namespace zoe2 {
	namespace detail {

		// ---- Game addresses (RVA, image base 0) ----------------------------------------------------------------------------
		// Addresses are RVAs (module base + RVA). The full version is Denuvo-protected: its loader code sits 0x1B100 higher
		// than in the demo, and some functions there are only a `jmp` stub to a moved body (marked "stub").
		struct Addresses {
			uintptr_t StageLoad_Begin;     // (const char* stage) -> ctx
			uintptr_t StageLoad_Parse;     // Stage_Dat_ParseDataConfig (ctx) -> busy          full: stub
			uintptr_t StageLoad_End;       // (ctx)
			uintptr_t Sound_SectorOf;      // (u32 pack) -> sector relative to g_StageSector
			uintptr_t Data_Register;       // (u32 hash, u8 mode, void* data, u32 flags, s32 size)   full: stub
			uintptr_t Stage_InitFile;      // (void* data, u32 extHash, u32 nameHash)              full: stub
			uintptr_t Stage_PostInitFile;  // (const u32 tag[3])  HD .mdzx link (model.lst)
			uintptr_t Stage_LoadExtras;    // () extra cygames files for "cf01"                     full: stub
			uintptr_t Game_Alloc;          // (u32 size, u8 pool, u8 align)
			uintptr_t IO_Poll;             // () -> nonzero while a read is pending                 full: stub
			uintptr_t LangFilter;          // (bool resident, u32 nameHash) -> bool load
			uintptr_t g_StageSector;       // s32, TOC sector of the last STAGE.DAT stage
			uintptr_t g_CurCtx;            // ctx* (read by ParseDataConfig on entry)
			uintptr_t g_StageName;         // char[32]
			uintptr_t g_StateLog0;         // u32
			uintptr_t g_StateLog1;         // u32
			uintptr_t g_Settings;          // ptr, +0x5C = 0x162 / 0x163 filter
			uintptr_t g_InitResidentOff;   // u8, 1 while a RESIDENT file is initialized (handler data becomes resident too)
			uintptr_t g_InitCopied;        // u8, 1 while a RESIDENT file is initialized (pool 2 allocations go to the resident heap)
			uintptr_t g_Deferred;          // u32* {extHash, nameHash}, init deferred to the next file
			uintptr_t g_DeferredArg;
			uintptr_t g_HandlerTable;      // {u32 extHash, pad, fn} x count, 0x18 each
			uintptr_t g_HandlerCount;      // u8
			uintptr_t g_DataTable;         // {u32 hash, u32 flags, u8 resident, pad, void* data, s32 size} x count, 0x20 each
			uintptr_t g_DataCount;         // u16
			uintptr_t g_Scratch0;          // cleared (0x4000) before each normal file
			uintptr_t g_Scratch1;          // cleared (0xC000) before each normal file
		};

		constexpr Addresses kDemo = {
			0x1AB320, 0x1AA850, 0x1AB5C0, 0x1AB640,
			0x1A80B0, 0x1A8680, 0x1AA2F0, 0x1A9B10, 0x1AD310, 0x12FFB0, 0x77580,
			0x3879C0C, 0x3879C00, 0x151A500, 0xFB1D08, 0xFB1D0C, 0x151E228,
			0x1515DF6, 0x151E104, 0x151C738, 0x150F730, 0x151C5A0, 0x1515D23,
			0x151A520, 0x15194D4, 0x14FCBE0, 0x14F0BE0,
		};

		constexpr Addresses kFull = {
			0x1C6420, 0x1C5950, 0x1C66C0, 0x1C6740,
			0x1C31B0, 0x1C3780, 0x1C53F0, 0x1C4C10, 0x1C8410, 0x14B4B0, 0x8A9C0,
			0x38A318C, 0x38A3180, 0x1542708, 0xFD767C, 0xFD7678, 0x15441D8,
			0x153BD36, 0x1544087, 0x1542748, 0x15356C0, 0x1542570, 0x153BD35,
			0x15404F0, 0x153F4E4, 0x1516C10, 0x151AC10,
		};

		inline const Addresses* A = &kDemo;   // chosen in InstallLooseStageHooks() from ZOE2_IS_DEMO

		constexpr uint32_t LOGO_STAGE_HASH = 0x54E067CE;   // stage that also loads the Cygames logo (ParseDataConfig state 4)
		constexpr uint32_t SOUND_SECTION_TAG = 0x7F000010;

		// Data table flags (entry +4)
		constexpr uint32_t DF_FREE = 0x01;  // release frees the data (no GPU cleanup on stage release)
		constexpr uint32_t DF_HIDDEN = 0x02;  // skipped by lookups
		constexpr uint32_t DF_FREE_UNTAG = 0x04;  // release frees the data AND destroys the GPU objects tagged with the hash (0x124140)
		constexpr uint32_t DF_LOOSE = 0x10;  // ours: marks entries this loader registered (not tested by the game)
		constexpr uint32_t EXT_TEX = 0x1E5452, EXT_MDZ = 0x3B12FB;

		inline const wchar_t* kLooseRoot = L"Tool\\StageDec\\stage";  // relative to the game (exe) folder

		using Begin_t = void* (__fastcall*)(const char* stage);
		using Parse_t = int(__fastcall*)(void* ctx);
		using End_t = void(__fastcall*)(void* ctx);
		using SectorOf_t = int(__fastcall*)(uint32_t tag);
		using DataReg_t = void(__fastcall*)(uint32_t, uint8_t, void*, uint32_t, int32_t);
		using InitFile_t = void(__fastcall*)(void*, uint32_t, uint32_t);
		using PostInit_t = void(__fastcall*)(const uint32_t* tag);
		using Void_t = void(__fastcall*)();
		using Alloc_t = void* (__fastcall*)(uint32_t, uint8_t, uint8_t);
		using IOPoll_t = int(__fastcall*)();
		using Lang_t = bool(__fastcall*)(bool, uint32_t);
		using Handler_t = void(__fastcall*)(void*, uint32_t);

		inline uintptr_t g_base;
		inline Begin_t   Real_Begin;
		inline Parse_t   Real_Parse;
		inline End_t     Real_End;
		inline SectorOf_t Real_SectorOf;

		struct LooseSound { uint32_t tag; int32_t sector; };   // tag = sound pack number the game asks for
		inline std::vector<LooseSound> g_sound;   // sound entries of the current loose stage
		inline bool g_soundLoose = false;         // current stage came from data.cnf
		template <class T> inline T& G(uintptr_t rva) { return *(T*)(g_base + rva); }
		template <class F> inline F Fn(uintptr_t rva) { return (F)(g_base + rva); }

		inline uint32_t ZoeHash(const char* s)   // same as 0x6FBD0
		{
			uint32_t h = 0;
			for (uint32_t i = 0; s[i]; ++i) {
				int32_t  c = (signed char)s[i];
				uint32_t n = (h >> 3) + ((uint32_t)c << (i & 15)) + (uint32_t)c;
				n |= h << (c & 15);
				h += n;
			}
			return h;
		}

		// ---- Our stage context ---------------------------------------------------------------------------------------------
		enum { KIND_NOCACHE = 0, KIND_CACHE = 1, KIND_RESIDENT = 2 };
		struct LooseFile { int kind; uint32_t name, ext; std::wstring path; };

		struct LooseCtx {
			uint8_t  game[0x70];   // same layout as the game's ctx where it matters: +0x10 state, +0x68 stage hash
			uint32_t magic;
			std::vector<LooseFile> files;
			size_t   next;
			int      lastKind;
		};
		constexpr uint32_t LOOSE_MAGIC = 0x45534C5A;   // "ZLSE"
		constexpr int STATE_LOOSE = 0x100;   // ours; 3 = done, 4 = logo (both handled by the original function)

		inline int& CtxState(LooseCtx* c) { return *(int*)(c->game + 0x10); }
		inline uint32_t& CtxHash(LooseCtx* c) { return *(uint32_t*)(c->game + 0x68); }
		inline LooseCtx* AsLoose(void* ctx) { auto* c = (LooseCtx*)ctx; return (c && c->magic == LOOSE_MAGIC) ? c : nullptr; }

		inline std::wstring Widen(const std::string& s)
		{
			std::wstring w(s.size() + 1, L'\0');
			int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], (int)w.size());
			w.resize(n > 0 ? n - 1 : 0);
			return w;
		}

		// "0x" + 8 hex digits
		inline bool HexName(const std::string& s, uint32_t& out)
		{
			if (s.size() != 10 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
			for (size_t i = 2; i < 10; ++i) if (!isxdigit((unsigned char)s[i])) return false;
			out = (uint32_t)strtoul(s.c_str() + 2, nullptr, 16);
			return true;
		}

		inline bool ReadList(const std::wstring& dir, std::vector<LooseFile>& out, std::vector<LooseSound>& sound)
		{
			FILE* f = _wfopen((dir + L"\\data.cnf").c_str(), L"r");
			if (!f) return false;
			int kind = -1;   // -1 = a section that is not loaded (.binary, .sound, unknown)
			std::wstring section;
			bool inSound = false;
			char line[1024];
			while (fgets(line, sizeof line, f)) {
				char tok[512] = {};
				if (sscanf(line, " %511s", tok) != 1) continue;   // blank line
				if (tok[0] == '.') {
					if (!_stricmp(tok, ".nocache"))  kind = KIND_NOCACHE;
					else if (!_stricmp(tok, ".cache"))    kind = KIND_CACHE;
					else if (!_stricmp(tok, ".resident")) kind = KIND_RESIDENT;
					else                                  kind = -1;
					inSound = !_stricmp(tok, ".sound");
					section = Widen(tok);
					continue;
				}
				if (inSound) {
					char file[512] = {}, secTok[32] = {};
					if (sscanf(line, " %511s %31s", file, secTok) == 2) {
						unsigned pack = 0;
						if (_strnicmp(file, "SoundPack", 9) != 0 || sscanf(file + 9, "%u", &pack) != 1)
							pack = (unsigned)sound.size();
						sound.push_back({ pack, (int32_t)strtoul(secTok, nullptr, 0) });
					}
					continue;
				}
				if (kind < 0) continue;

				std::string fn = tok;
				size_t dot = fn.find_last_of('.');
				std::string stem = fn.substr(0, dot), ext = dot == std::string::npos ? "" : fn.substr(dot + 1);

				LooseFile lf;
				lf.kind = kind;
				if (!HexName(stem, lf.name)) lf.name = ZoeHash(fn.c_str());
				if (!HexName(ext, lf.ext))   lf.ext = ZoeHash(ext.c_str());
				lf.path = dir + L"\\" + section + L"\\" + Widen(fn);
				out.push_back(lf);
			}
			fclose(f);
			return !out.empty();
		}

		inline void* ReadToGameMemory(const std::wstring& path, uint8_t pool, int32_t& size)
		{
			HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE) return nullptr;
			LARGE_INTEGER sz{};
			void* buf = nullptr;
			if (GetFileSizeEx(h, &sz) && sz.QuadPart < 0x7FFFFFFF) {
				size = (int32_t)sz.QuadPart;
				buf = Fn<Alloc_t>(A->Game_Alloc)(size ? (uint32_t)size : 16, pool, 0x10);
				DWORD got = 0;
				if (buf && size && (!ReadFile(h, buf, (DWORD)size, &got, nullptr) || got != (DWORD)size)) buf = nullptr;
			}
			CloseHandle(h);
			return buf;
		}

		inline void CallHandler(uint32_t ext, void* data, uint32_t name)
		{
			uint8_t count = G<uint8_t>(A->g_HandlerCount);
			uint8_t* t = (uint8_t*)(g_base + A->g_HandlerTable);
			for (int i = 0; i < count; ++i, t += 0x18)
				if (*(uint32_t*)t == ext) { (*(Handler_t*)(t + 8))(data, name); return; }
		}

		// True if a visible table entry with this hash was registered by an HD loader (Data_Register mode 3/4 sets flags |= 4:
		// cygames/mdz extras via 0x1A9CC0, .mdzx via 0x1AA2F0) and not by this loader.
		inline bool HasHdEntry(uint32_t hash)
		{
			uint16_t count = G<uint16_t>(A->g_DataCount);
			const uint8_t* e = (const uint8_t*)(g_base + A->g_DataTable);
			for (uint16_t i = 0; i < count; ++i, e += 0x20) {
				uint32_t h = *(const uint32_t*)e, flags = *(const uint32_t*)(e + 4);
				if (h == hash && !(flags & DF_HIDDEN) && (flags & DF_FREE_UNTAG) && !(flags & DF_LOOSE)) return true;
			}
			return false;
		}

		// One file, as the walker does it (0x1AB003..0x1AB244)
		inline void LoadOne(const LooseFile& lf, int lang)
		{
			// init deferred by the previous file
			if (uint32_t* d = G<uint32_t*>(A->g_Deferred)) {
				CallHandler(d[0], (void*)(g_base + A->g_DeferredArg), d[1]);
				G<uint32_t*>(A->g_Deferred) = nullptr;
			}

			// NOCACHE and CACHE are handled the same way by the PC walker; only RESIDENT differs.
			bool copied = lf.kind == KIND_RESIDENT;
			if (HasHdEntry(lf.name)) return;   // an HD copy is loaded: keep it, don't load the standard file over it
			if (lang == 0x162 && !copied) return;
			if (lang == 0x163 && (lf.ext == EXT_TEX || lf.ext == EXT_MDZ) && !Fn<Lang_t>(A->LangFilter)(copied, lf.name)) return;

			int32_t size = 0;
			void* buf = ReadToGameMemory(lf.path, copied ? 1 : 2, size);
			if (!buf) return;   // missing file: skipped, like a filtered one
			const uint32_t tag[3] = { lf.ext, lf.name, 0 };

			if (copied) {
				// table byte 0 + resident heap: the stage release (0x1A81C0) keeps byte-0 entries; only the resident release
				// (0x1A83B0, called at 0x1717FF) frees them, and it also destroys their GPU objects (0x124140) itself
				Fn<DataReg_t>(A->Data_Register)(lf.name, 0, buf, DF_FREE | DF_LOOSE, size);
				G<uint8_t>(A->g_InitResidentOff) = 1;
				G<uint8_t>(A->g_InitCopied) = 1;
				Fn<InitFile_t>(A->Stage_InitFile)(buf, lf.ext, lf.name);
				G<uint8_t>(A->g_InitResidentOff) = 1;
				Fn<PostInit_t>(A->Stage_PostInitFile)(tag);
				G<uint8_t>(A->g_InitResidentOff) = 0;
				G<uint8_t>(A->g_InitCopied) = 0;
			}
			else {
				memset((void*)(g_base + A->g_Scratch0), 0, 0x4000);
				memset((void*)(g_base + A->g_Scratch1), 0, 0xC000);
				// table byte 1: freed when the stage is released (0x1A81C0). DF_FREE_UNTAG, not DF_FREE: with DF_FREE the
				// release skips 0x124140(hash), so the textures created from this file outlive it and the next stage that
				// loads the same name finds the stale ones (in the archive only the section owner has DF_FREE; every other
				// file has flags 0 and gets 0x124140)
				Fn<DataReg_t>(A->Data_Register)(lf.name, 1, buf, DF_FREE_UNTAG | DF_LOOSE, size);
				G<uint8_t>(A->g_InitResidentOff) = 0;
				Fn<InitFile_t>(A->Stage_InitFile)(buf, lf.ext, lf.name);
				Fn<PostInit_t>(A->Stage_PostInitFile)(tag);
			}
		}

		// ---- Hooks ---------------------------------------------------------------------------------------------------------
		inline void* __fastcall Hook_Begin(const char* stage)
		{
			wchar_t exe[MAX_PATH];
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			std::wstring dir = exe;
			dir = dir.substr(0, dir.find_last_of(L"\\/")) + L"\\" + kLooseRoot + L"\\" + Widen(stage);

			std::vector<LooseFile> files;
			std::vector<LooseSound> sound;
			if (!ReadList(dir, files, sound)) {                    // no list: STAGE.DAT
				g_soundLoose = false;
				g_sound.clear();
				return Real_Begin(stage);
			}
			g_sound = std::move(sound);
			g_soundLoose = true;
			G<int32_t>(A->g_StageSector) = 0;   // only the sound callers read it: data.cnf sectors are then used as they are

			while (Fn<IOPoll_t>(A->IO_Poll)()) Sleep(0);         // as the original: wait for pending reads

			auto* c = new LooseCtx{};
			c->magic = LOOSE_MAGIC;
			c->files = std::move(files);
			CtxState(c) = STATE_LOOSE;
			CtxHash(c) = ZoeHash(stage);

			char* name = &G<char>(A->g_StageName);
			memset(name, 0, 32);
			strncpy(name, stage, 31);
			G<uint32_t>(A->g_StateLog0) = 0;
			G<uint32_t>(A->g_StateLog1) = 0;
			G<void*>(A->g_CurCtx) = c;
			return c;
		}

		inline int __fastcall Hook_Parse(void* ctx)
		{
			LooseCtx* c = AsLoose(ctx);
			if (!c || CtxState(c) != STATE_LOOSE) return Real_Parse(ctx);   // STAGE.DAT stage, or our states 3/4

			int lang = *(int*)(G<uint8_t*>(A->g_Settings) + 0x5C);
			ULONGLONG start = GetTickCount64();
			while (c->next < c->files.size()) {                   // ~8 ms of loading per frame
				const LooseFile& lf = c->files[c->next++];
				c->lastKind = lf.kind;
				LoadOne(lf, lang);
				if (GetTickCount64() - start >= 8) return 1;
			}

			// end of the list, as the walker does it (0x1AB2A3..0x1AB2C7)
			if (c->lastKind != KIND_RESIDENT) Fn<Void_t>(A->Stage_LoadExtras)();
			CtxState(c) = 3;
			if (CtxHash(c) != LOGO_STAGE_HASH) return 0;          // done
			CtxState(c) = 4;                                      // logo: next calls go to the original function
			return 1;
		}

		// Sound pack request: give back the sector from data.cnf (the callers add g_StageSector, set to 0 by the loose Begin)
		inline int __fastcall Hook_SectorOf(uint32_t tag)
		{
			if (!g_soundLoose) return Real_SectorOf(tag);
			if (tag == SOUND_SECTION_TAG && !g_sound.empty()) return g_sound[0].sector;
			for (const LooseSound& e : g_sound)
				if (e.tag == tag) return e.sector;
			return 0;   // not found: same as the original (the driver finds no bank and reports done)
		}

		inline void __fastcall Hook_End(void* ctx)
		{
			if (LooseCtx* c = AsLoose(ctx)) { c->magic = 0; delete c; return; }
			Real_End(ctx);
		}

		// Hook one function. A Denuvo `jmp` stub (full version) is redirected in place: the stub's jmp is replaced by an
		// absolute jmp to the hook and "real" becomes the stub's old target, so the moved Denuvo body is never patched.
		// Any other function goes through Detours (call between DetourTransactionBegin/Commit).
		struct HookSite { uint8_t* stub = nullptr; uint8_t saved[14] = {}; };
		inline HookSite g_sites[4];

		inline bool IsJmpStub(const uint8_t* p)
		{
			if (p[0] != 0xE9) return false;
			for (int i = 5; i < 14; ++i) if (p[i] != 0xCC) return false;   // room for a 14-byte absolute jmp
			return true;
		}

		inline void AttachHook(HookSite& site, PVOID& real, PVOID hook)
		{
			uint8_t* p = (uint8_t*)real;
			if (!IsJmpStub(p)) { DetourAttach(&real, hook); return; }
			real = p + 5 + *(int32_t*)(p + 1);
			site.stub = p;
			memcpy(site.saved, p, sizeof site.saved);
			DWORD old;
			VirtualProtect(p, 14, PAGE_EXECUTE_READWRITE, &old);
			p[0] = 0xFF; p[1] = 0x25; *(int32_t*)(p + 2) = 0;   // jmp [rip+0]
			*(void**)(p + 6) = hook;
			VirtualProtect(p, 14, old, &old);
			FlushInstructionCache(GetCurrentProcess(), p, 14);
		}

		inline void DetachHook(HookSite& site, PVOID& real, PVOID hook)
		{
			if (!site.stub) { DetourDetach(&real, hook); return; }
			DWORD old;
			VirtualProtect(site.stub, 14, PAGE_EXECUTE_READWRITE, &old);
			memcpy(site.stub, site.saved, sizeof site.saved);
			VirtualProtect(site.stub, 14, old, &old);
			FlushInstructionCache(GetCurrentProcess(), site.stub, 14);
			real = site.stub;
			site.stub = nullptr;
		}

	} // namespace detail

	// Mod::Is_Demo picks the address table (declare Mod before including this header, or define ZOE2_IS_DEMO yourself).
	inline bool InstallLooseStageHooks()
	{
		using namespace detail;
		A = ZOE2_IS_DEMO ? &kDemo : &kFull;
		g_base = (uintptr_t)GetModuleHandleW(nullptr);

		// StageLoad_Begin starts the same way in both builds: refuse to hook another exe
		const uint8_t begin[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57 };
		if (memcmp((void*)(g_base + A->StageLoad_Begin), begin, sizeof begin) != 0) return false;

		Real_Begin = Fn<Begin_t>(A->StageLoad_Begin);
		Real_Parse = Fn<Parse_t>(A->StageLoad_Parse);
		Real_End = Fn<End_t>(A->StageLoad_End);
		Real_SectorOf = Fn<SectorOf_t>(A->Sound_SectorOf);

		DetourTransactionBegin();
		DetourUpdateThread(GetCurrentThread());
		AttachHook(g_sites[0], (PVOID&)Real_Begin, (PVOID)Hook_Begin);
		AttachHook(g_sites[1], (PVOID&)Real_Parse, (PVOID)Hook_Parse);
		AttachHook(g_sites[2], (PVOID&)Real_End, (PVOID)Hook_End);
		AttachHook(g_sites[3], (PVOID&)Real_SectorOf, (PVOID)Hook_SectorOf);
		return DetourTransactionCommit() == NO_ERROR;
	}

	inline void RemoveLooseStageHooks()
	{
		using namespace detail;
		DetourTransactionBegin();
		DetourUpdateThread(GetCurrentThread());
		DetachHook(g_sites[0], (PVOID&)Real_Begin, (PVOID)Hook_Begin);
		DetachHook(g_sites[1], (PVOID&)Real_Parse, (PVOID)Hook_Parse);
		DetachHook(g_sites[2], (PVOID&)Real_End, (PVOID)Hook_End);
		DetachHook(g_sites[3], (PVOID&)Real_SectorOf, (PVOID)Hook_SectorOf);
		DetourTransactionCommit();
	}

} // namespace zoe2