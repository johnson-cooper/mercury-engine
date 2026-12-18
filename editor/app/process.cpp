#include "process.hpp"

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

namespace fs = std::filesystem;

namespace p2e {

#ifdef _WIN32
namespace {

std::wstring widen(const std::string& text)
{
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    std::wstring out(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), static_cast<int>(out.size()));
    return out;
}

// One argument as the Microsoft C runtime splits a command line back apart.
void quote(std::wstring& line, const std::wstring& arg)
{
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        line += arg;
        return;
    }
    line += L'"';
    std::size_t slashes = 0;
    for (const wchar_t c : arg) {
        if (c == L'\\') {
            slashes++;
            continue;
        }
        line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        line += c;
    }
    line.append(slashes * 2, L'\\');
    line += L'"';
}

std::string lastError()
{
    char* text = nullptr;
    const DWORD code = GetLastError();
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
                   reinterpret_cast<char*>(&text), 0, nullptr);
    std::string out = text ? text : "error " + std::to_string(code);
    LocalFree(text);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return out;
}

} // namespace

bool Process::start(const std::vector<std::string>& args, const fs::path& cwd, bool capture, std::string& error)
{
    if (handle_ || args.empty()) {
        error = handle_ ? "already running" : "no program";
        return false;
    }
    std::wstring line;
    for (const auto& a : args) {
        if (!line.empty()) line += L' ';
        quote(line, widen(a));
    }

    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    const HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                   OPEN_EXISTING, 0, nullptr);
    if (capture && CreatePipe(&read, &write, &inherit, 1 << 16)) SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    if (nul == INVALID_HANDLE_VALUE || (capture && !read)) {
        error = lastError();
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        return false;
    }

    // Only these handles go to the child, so it cannot hold open anything else of ours.
    HANDLE handles[2] = {nul, write};
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<unsigned char> storage(bytes);
    const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = nul;
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = capture ? write : nul;
    startup.lpAttributeList = list;
    PROCESS_INFORMATION info{};
    BOOL started = FALSE;
    if (InitializeProcThreadAttributeList(list, 1, 0, &bytes)) {
        if (UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles,
                                      (capture ? 2 : 1) * sizeof(HANDLE), nullptr, nullptr))
            started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE,
                                     CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED, nullptr,
                                     cwd.empty() ? nullptr : cwd.c_str(), &startup.StartupInfo, &info);
        if (!started) error = lastError();
        DeleteProcThreadAttributeList(list);
    } else {
        error = lastError();
    }
    CloseHandle(nul);
    if (write) CloseHandle(write);
    if (!started) {
        if (read) CloseHandle(read);
        return false;
    }
    // A job, so that cancelling also ends the compilers a build tool started.
    job_ = CreateJobObjectW(nullptr, nullptr);
    if (job_ && !AssignProcessToJobObject(job_, info.hProcess)) {
        CloseHandle(job_);
        job_ = nullptr;
    }
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    handle_ = info.hProcess;
    pipe_ = read;
    return true;
}

bool Process::poll(std::string& output, int& exitCode, std::size_t readLimit)
{
    if (!handle_) return false;
    // Check for the exit first, so output written before it is still read below.
    const bool finished = WaitForSingleObject(handle_, 0) == WAIT_OBJECT_0;
    char buffer[4096];
    for (DWORD available = 0, n = 0; readLimit && pipe_ && PeekNamedPipe(pipe_, nullptr, 0, nullptr, &available, nullptr) && available;) {
        const auto limit = static_cast<DWORD>(std::min({readLimit, sizeof buffer, static_cast<std::size_t>(available)}));
        if (!ReadFile(pipe_, buffer, limit, &n, nullptr) || !n) break;
        output.append(buffer, n);
        readLimit -= n;
    }
    if (!finished) return false;
    DWORD code = 1;
    GetExitCodeProcess(handle_, &code);
    exitCode = static_cast<int>(code);
    release();
    return true;
}

void Process::kill()
{
    if (!handle_) return;
    if (job_) TerminateJobObject(job_, 1);
    else TerminateProcess(handle_, 1);
    WaitForSingleObject(handle_, 5000);
    release();
}

void Process::release()
{
    for (void** h : {&handle_, &job_, &pipe_}) {
        if (*h) CloseHandle(*h);
        *h = nullptr;
    }
}

#else // SDL already does this well where there are no console windows

bool Process::start(const std::vector<std::string>& args, const fs::path& cwd, bool capture, std::string& error)
{
    if (handle_ || args.empty()) {
        error = handle_ ? "already running" : "no program";
        return false;
    }
    std::vector<const char*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    const SDL_PropertiesID props = SDL_CreateProperties();
    const std::string directory = cwd.string();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    if (!directory.empty())
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, directory.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, capture ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    if (capture) SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    handle_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!handle_) error = SDL_GetError();
    return handle_ != nullptr;
}

bool Process::poll(std::string& output, int& exitCode, std::size_t readLimit)
{
    if (!handle_) return false;
    SDL_Process* process = static_cast<SDL_Process*>(handle_);
    const bool finished = SDL_WaitProcess(process, false, &exitCode);
    SDL_IOStream* stream = SDL_GetProcessOutput(process);
    char buffer[4096];
    for (std::size_t n; readLimit && stream && (n = SDL_ReadIO(stream, buffer, std::min(readLimit, sizeof buffer))) > 0;) {
        output.append(buffer, n);
        readLimit -= n;
    }
    if (!finished) return false;
    release();
    return true;
}

void Process::kill()
{
    if (!handle_) return;
    SDL_KillProcess(static_cast<SDL_Process*>(handle_), true);
    SDL_WaitProcess(static_cast<SDL_Process*>(handle_), true, nullptr);
    release();
}

void Process::release()
{
    if (handle_) SDL_DestroyProcess(static_cast<SDL_Process*>(handle_));
    handle_ = nullptr;
}

#endif

} // namespace p2e
