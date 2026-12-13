/*=============================================================================
Blobby Volley 2 - in-game updates (community build). See Updater.h.
=============================================================================*/
#include "Updater.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#include <physfs.h>
#include <SDL.h>

#include "Global.h"

#if defined(__ANDROID__)
	#include <jni.h>
	#define UPD_PLATFORM "android"
#elif defined(_WIN32)
	#include <windows.h>
	#define UPD_PLATFORM "windows"
#elif defined(__APPLE__)
	#include <unistd.h>
	#define UPD_PLATFORM "mac"
#else
	#include <unistd.h>
	#define UPD_PLATFORM "linux"
#endif

namespace Updater
{
namespace
{
	// Update manifest, set at build time: cmake -DBLOBBY_UPDATE_MANIFEST=https://host/path/update.txt
	// Empty (the default): no update check, unless BLOBBY_UPDATE_URL is set.
#ifdef BLOBBY_UPDATE_MANIFEST
	const char* const DEFAULT_URL = BLOBBY_UPDATE_MANIFEST;
#else
	const char* const DEFAULT_URL = "";
#endif

	std::mutex gLock;
	Status gStatus = Status::IDLE;
	std::string gMessage;
	std::string gOfferVersion;
	std::string gOfferUrl;
	std::atomic<bool> gQuit{false};
	bool gChecked = false;

	void set(Status s, const std::string& msg)
	{
		std::lock_guard<std::mutex> l(gLock);
		gStatus = s;
		gMessage = msg;
	}

	std::string manifestUrl()
	{
		const char* e = std::getenv("BLOBBY_UPDATE_URL");
		return e && *e ? e : DEFAULT_URL;
	}

	// only plain URLs on the manifest's own site are ever fetched
	bool safeUrl(const std::string& u)
	{
		std::vector<std::string> ok;
		std::string t = manifestUrl();
		if (!t.empty())
		{
			std::size_t p = t.find("://");
			std::size_t s = p == std::string::npos ? std::string::npos : t.find('/', p + 3);
			if (s != std::string::npos)
				ok.push_back(t.substr(0, s + 1));
		}
		if (u.size() > 300 || std::none_of(ok.begin(), ok.end(), [&](const std::string& p) { return u.compare(0, p.size(), p) == 0; }))
			return false;
		return std::all_of(u.begin(), u.end(), [](char c) {
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || std::string("-._~/:%+").find(c) != std::string::npos;
		});
	}

#if defined(__ANDROID__)
	struct Jni
	{
		JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
		jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
		jclass cls = activity ? env->GetObjectClass(activity) : nullptr;
		~Jni() { if (cls) env->DeleteLocalRef(cls); if (activity) env->DeleteLocalRef(activity); }
	};

	bool fetch(const std::string& url, std::string& out)
	{
		Jni j;
		if (!j.cls) return false;
		jmethodID m = j.env->GetStaticMethodID(j.cls, "blobbyHttpGet", "(Ljava/lang/String;)Ljava/lang/String;");
		if (!m) { j.env->ExceptionClear(); return false; }
		jstring ju = j.env->NewStringUTF(url.c_str());
		jstring r = static_cast<jstring>(j.env->CallStaticObjectMethod(j.cls, m, ju));
		j.env->DeleteLocalRef(ju);
		if (j.env->ExceptionCheck()) { j.env->ExceptionClear(); return false; }
		if (!r) return false;
		const char* s = j.env->GetStringUTFChars(r, nullptr);
		out = s;
		j.env->ReleaseStringUTFChars(r, s);
		j.env->DeleteLocalRef(r);
		return true;
	}

	void install(const std::string& url)
	{
		{
			Jni j;
			jmethodID m = j.cls ? j.env->GetStaticMethodID(j.cls, "blobbyInstallApk", "(Ljava/lang/String;)V") : nullptr;
			if (!m) { if (j.cls) j.env->ExceptionClear(); set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
			jstring ju = j.env->NewStringUTF(url.c_str());
			j.env->CallStaticVoidMethod(j.cls, m, ju);
			j.env->DeleteLocalRef(ju);
			if (j.env->ExceptionCheck()) { j.env->ExceptionClear(); set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
		}
		set(Status::WORKING, "DOWNLOADING...");
		for (int i = 0; i < 1200; i++)	// 10 minutes
		{
			SDL_Delay(500);
			int st = 0;
			{
				Jni j;
				jmethodID m = j.cls ? j.env->GetStaticMethodID(j.cls, "blobbyUpdateState", "()I") : nullptr;
				if (m) st = j.env->CallStaticIntMethod(j.cls, m);
				else if (j.cls) j.env->ExceptionClear();
			}
			if (st == 2) { set(Status::WORKING, "CONFIRM THE INSTALL"); return; }
			if (st < 0) { set(Status::FAILED, "DOWNLOAD FAILED"); return; }
		}
		set(Status::FAILED, "DOWNLOAD TIMED OUT");
	}

#elif defined(_WIN32)
	std::wstring wide(const std::string& s)
	{
		int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
		std::wstring w(n > 0 ? n - 1 : 0, L'\0');
		if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
		return w;
	}

	std::wstring sysTool(const wchar_t* exe)
	{
		wchar_t dir[MAX_PATH];
		UINT n = GetSystemDirectoryW(dir, MAX_PATH);
		return std::wstring(dir, n) + L"\\" + exe;
	}

	// run a program without a console window, wait for it, return its exit code (-1: could not start)
	int run(const std::wstring& app, const std::wstring& args, const std::wstring& cwd, bool wait = true)
	{
		std::wstring cmd = L"\"" + app + L"\" " + args;
		STARTUPINFOW si = {};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(app.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
		                    cwd.empty() ? nullptr : cwd.c_str(), &si, &pi))
			return -1;
		DWORD code = 0;
		if (wait)
		{
			WaitForSingleObject(pi.hProcess, INFINITE);
			GetExitCodeProcess(pi.hProcess, &code);
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return int(code);
	}

	bool fetch(const std::string& url, std::string& out)
	{
		wchar_t tmp[MAX_PATH];
		DWORD n = GetTempPathW(MAX_PATH, tmp);
		std::wstring file = std::wstring(tmp, n) + L"blobby-update.txt";
		DeleteFileW(file.c_str());
		if (run(sysTool(L"curl.exe"), L"-fsSL --max-time 15 -o \"" + file + L"\" " + wide(url), L"") != 0)
			return false;
		FILE* f = _wfopen(file.c_str(), L"rb");
		if (!f) return false;
		char buf[4096];
		std::size_t r;
		while ((r = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 65536)
			out.append(buf, r);
		fclose(f);
		DeleteFileW(file.c_str());
		return true;
	}

	void install(const std::string& url)
	{
		char* bp = SDL_GetBasePath();
		if (!bp) { set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
		std::wstring base = wide(bp);
		SDL_free(bp);
		wchar_t self[MAX_PATH];
		DWORD sn = GetModuleFileNameW(nullptr, self, MAX_PATH);
		std::wstring exe(self, sn);
		exe = exe.substr(exe.find_last_of(L"\\/") + 1);
		if (std::any_of(exe.begin(), exe.end(), [](wchar_t c) { return c > 126 || c == L'"' || c == L'%'; }))
		{
			set(Status::FAILED, "UPDATE NOT POSSIBLE");
			return;
		}
		if (GetFileAttributesW(sysTool(L"curl.exe").c_str()) == INVALID_FILE_ATTRIBUTES ||
		    GetFileAttributesW(sysTool(L"tar.exe").c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			set(Status::FAILED, "NEEDS WINDOWS 10 OR NEWER");
			return;
		}
		run(sysTool(L"cmd.exe"), L"/c if exist _update rmdir /s /q _update", base);
		if (!CreateDirectoryW((base + L"_update").c_str(), nullptr) || !CreateDirectoryW((base + L"_update\\x").c_str(), nullptr))
		{
			set(Status::FAILED, "NO WRITE ACCESS TO GAME FOLDER");
			return;
		}
		set(Status::WORKING, "DOWNLOADING...");
		if (run(sysTool(L"curl.exe"), L"-fsSL --max-time 600 -o _update\\pkg.zip " + wide(url), base) != 0)
		{
			set(Status::FAILED, "DOWNLOAD FAILED");
			return;
		}
		set(Status::WORKING, "UNPACKING...");
		if (run(sysTool(L"tar.exe"), L"-xf _update\\pkg.zip -C _update\\x", base) != 0)
		{
			set(Status::FAILED, "UNPACKING FAILED");
			return;
		}
		// the package holds one folder with the game in it
		WIN32_FIND_DATAW fd;
		HANDLE h = FindFirstFileW((base + L"_update\\x\\*").c_str(), &fd);
		std::wstring top;
		if (h != INVALID_HANDLE_VALUE)
		{
			do
				if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.')
					top = fd.cFileName;
			while (FindNextFileW(h, &fd));
			FindClose(h);
		}
		if (top.empty() || GetFileAttributesW((base + L"_update\\x\\" + top + L"\\" + exe).c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			set(Status::FAILED, "PACKAGE INCOMPLETE");
			return;
		}
		std::ostringstream s;
		const unsigned long pid = GetCurrentProcessId();
		std::string exeA(exe.begin(), exe.end());
		s << "@echo off\r\ncd /d \"%~dp0..\"\r\n"
		  << ":w\r\ntasklist /FI \"PID eq " << pid << "\" /NH | find \"" << pid << "\" >nul && (ping -n 2 127.0.0.1 >nul & goto w)\r\n"
		  << "for /d %%d in (_update\\x\\*) do xcopy /e /y /q /i \"%%d\\*\" . >nul\r\n"
		  << "start \"\" \"" << exeA << "\"\r\n"
		  << "rmdir /s /q _update\r\n";
		FILE* f = _wfopen((base + L"_update\\run.cmd").c_str(), L"wb");
		if (!f) { set(Status::FAILED, "NO WRITE ACCESS TO GAME FOLDER"); return; }
		fputs(s.str().c_str(), f);
		fclose(f);
		SetEnvironmentVariableW(L"BLOBBY_UPDATED", L"1");	// the restarted game knows it was just updated
		if (run(sysTool(L"cmd.exe"), L"/c _update\\run.cmd", base, false) < 0)
		{
			set(Status::FAILED, "UPDATE NOT POSSIBLE");
			return;
		}
		set(Status::WORKING, "RESTARTING...");
		gQuit = true;
	}

#else	// Linux and macOS: the system's curl / wget and tar / ditto
	std::string q(const std::string& s)	// single-quote for sh
	{
		std::string r = "'";
		for (char c : s) r += c == '\'' ? std::string("'\\''") : std::string(1, c);
		return r + "'";
	}

	bool fetch(const std::string& url, std::string& out)
	{
		std::string cmd = "curl -fsSL --max-time 15 " + q(url) + " 2>/dev/null || wget -qO- -T 15 " + q(url) + " 2>/dev/null";
		FILE* p = popen(cmd.c_str(), "r");
		if (!p) return false;
		char buf[4096];
		std::size_t r;
		while ((r = fread(buf, 1, sizeof(buf), p)) > 0 && out.size() < 65536)
			out.append(buf, r);
		return pclose(p) == 0;
	}

	bool sh(const std::string& cmd) { return std::system(cmd.c_str()) == 0; }

	bool writeFile(const std::string& path, const std::string& text)
	{
		FILE* f = std::fopen(path.c_str(), "wb");
		if (!f) return false;
		std::fputs(text.c_str(), f);
		std::fclose(f);
		return true;
	}

	void install(const std::string& url)
	{
		char* bp = SDL_GetBasePath();
		if (!bp) { set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
		std::string base = bp;
		SDL_free(bp);
		const std::string pid = std::to_string(getpid());
#if defined(__APPLE__)
		std::size_t at = base.find(".app/Contents/");
		if (at == std::string::npos) { set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
		std::string app = base.substr(0, at + 4);
		std::string parent = app.substr(0, app.find_last_of('/') + 1);
		if (access(app.c_str(), W_OK) != 0 || access(parent.c_str(), W_OK) != 0)
		{
			set(Status::FAILED, "MOVE THE APP TO APPLICATIONS FIRST");
			return;
		}
		char tmpl[] = "/tmp/blobby-update-XXXXXX";
		if (!mkdtemp(tmpl)) { set(Status::FAILED, "UPDATE NOT POSSIBLE"); return; }
		std::string tmp = tmpl;
		set(Status::WORKING, "DOWNLOADING...");
		if (!sh("curl -fsSL --max-time 600 -o " + q(tmp + "/pkg.zip") + " " + q(url)))
		{
			set(Status::FAILED, "DOWNLOAD FAILED");
			return;
		}
		set(Status::WORKING, "UNPACKING...");
		if (!sh("ditto -x -k " + q(tmp + "/pkg.zip") + " " + q(tmp + "/x") + " && ls -d " + q(tmp + "/x") + "/*.app >/dev/null 2>&1"))
		{
			set(Status::FAILED, "UNPACKING FAILED");
			return;
		}
		std::string script =
			"#!/bin/sh\n"
			"while kill -0 " + pid + " 2>/dev/null; do sleep 0.3; done\n"
			"NEW=$(ls -d " + q(tmp + "/x") + "/*.app | head -n 1)\n"
			"[ -n \"$NEW\" ] || exit 1\n"
			"rm -rf " + q(app) + " && ditto \"$NEW\" " + q(app) + "\n"
			"rm -rf " + q(tmp) + "\n"
			"open " + q(app) + "\n";
		setenv("BLOBBY_UPDATED", "1", 1);
		if (!writeFile(tmp + "/run.sh", script) || !sh("nohup sh " + q(tmp + "/run.sh") + " >/dev/null 2>&1 </dev/null &"))
		{
			set(Status::FAILED, "UPDATE NOT POSSIBLE");
			return;
		}
#else
		if (access(base.c_str(), W_OK) != 0)
		{
			set(Status::FAILED, "NO WRITE ACCESS TO GAME FOLDER");
			return;
		}
		char self[4096];
		ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
		std::string exe = n > 0 ? std::string(self, n) : std::string("blobby-volley-2");
		exe = exe.substr(exe.find_last_of('/') + 1);
		const std::string u = base + "_update";
		set(Status::WORKING, "DOWNLOADING...");
		if (!sh("rm -rf " + q(u) + " && mkdir -p " + q(u + "/x") + " && { curl -fsSL --max-time 600 -o " + q(u + "/pkg") + " " + q(url) +
		        " 2>/dev/null || wget -q -T 600 -O " + q(u + "/pkg") + " " + q(url) + " 2>/dev/null; }"))
		{
			set(Status::FAILED, "DOWNLOAD FAILED");
			return;
		}
		set(Status::WORKING, "UNPACKING...");
		if (!sh("tar -xzf " + q(u + "/pkg") + " -C " + q(u + "/x") + " && ls " + q(u + "/x") + "/*/" + q(exe) + " >/dev/null 2>&1"))
		{
			set(Status::FAILED, "UNPACKING FAILED");
			return;
		}
		std::string script =
			"#!/bin/sh\n"
			"cd \"$(dirname \"$0\")/..\" || exit 1\n"
			"while kill -0 " + pid + " 2>/dev/null; do sleep 0.3; done\n"
			"for d in _update/x/*/; do cp -a \"$d.\" . ; done\n"
			"rm -rf _update\n"
			"exec ./" + q(exe) + "\n";
		setenv("BLOBBY_UPDATED", "1", 1);
		if (!writeFile(u + "/run.sh", script) || !sh("setsid sh " + q(u + "/run.sh") + " >/dev/null 2>&1 </dev/null &"))
		{
			set(Status::FAILED, "UPDATE NOT POSSIBLE");
			return;
		}
#endif
		set(Status::WORKING, "RESTARTING...");
		gQuit = true;
	}
#endif

	void check()
	{
		std::string text;
		if (!fetch(manifestUrl(), text))
		{
			set(Status::FAILED, "");	// offline: just don't offer anything
			return;
		}
		// lines: channel platform build version url
		std::istringstream in(text);
		std::string line;
		int best = BLOBBY_BUILD;
		std::string ver, url;
		while (std::getline(in, line))
		{
			std::istringstream l(line);
			std::string ch, pf, v, u;
			int b = 0;
			if (!(l >> ch >> pf >> b >> v >> u) || ch != channel() || pf != UPD_PLATFORM)
				continue;
			if (b > best && safeUrl(u) && v.size() < 24)
			{
				best = b;
				ver = v;
				url = u;
			}
		}
		std::lock_guard<std::mutex> l(gLock);
		if (url.empty())
		{
			gStatus = Status::UP_TO_DATE;
			gMessage = "";
		}
		else
		{
			gStatus = Status::AVAILABLE;
			gOfferVersion = ver;
			gOfferUrl = url;
			for (char& c : gOfferVersion) c = (c >= 'a' && c <= 'z') ? char(c - 32) : c;
			gMessage = gOfferVersion;
		}
	}
}

const std::string& channel()
{
	static std::string ch = [] {
		std::string c = "stable";
		if (PHYSFS_isInit())
		{
			PHYSFS_File* f = PHYSFS_openRead("channel.txt");
			if (f)
			{
				char buf[32] = {};
				PHYSFS_sint64 n = PHYSFS_readBytes(f, buf, sizeof(buf) - 1);
				PHYSFS_close(f);
				std::string s(buf, n > 0 ? std::size_t(n) : 0);
				if (s.compare(0, 7, "nightly") == 0)
					c = "nightly";
			}
		}
		return c;
	}();
	return ch;
}

bool nightly() { return channel() == "nightly"; }

std::string versionName()
{
	return nightly() ? std::string(NIGHTLY_VERSION) + " NIGHTLY " + std::to_string(BLOBBY_BUILD) : std::string(STABLE_VERSION);
}

void startCheck()
{
	{
		std::lock_guard<std::mutex> l(gLock);
		if (gChecked) return;
		gChecked = true;
		gStatus = Status::CHECKING;
	}
	channel();	// read it here, on the main thread
	if (std::getenv("BLOBBY_NO_UPDATE") || manifestUrl().empty()) { set(Status::UP_TO_DATE, ""); return; }
	std::thread(check).detach();
}

Status status()
{
	std::lock_guard<std::mutex> l(gLock);
	return gStatus;
}

std::string message()
{
	std::lock_guard<std::mutex> l(gLock);
	return gMessage;
}

void startUpdate()
{
	std::string url;
	{
		std::lock_guard<std::mutex> l(gLock);
		if (gStatus != Status::AVAILABLE) return;
		gStatus = Status::WORKING;
		gMessage = "PREPARING...";
		url = gOfferUrl;
	}
	std::thread(install, url).detach();
}

bool quitRequested() { return gQuit; }
}
