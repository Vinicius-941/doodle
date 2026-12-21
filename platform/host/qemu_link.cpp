#include "qemu_link.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
[[noreturn]] void fail(const char* operation, unsigned long code) {
    throw std::runtime_error(std::string(operation) + " (Windows " + std::to_string(code) + ")");
}

struct Handle {
    HANDLE value = nullptr;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

struct Endpoint {
    SOCKET value = INVALID_SOCKET;
    ~Endpoint() { if (value != INVALID_SOCKET) closesocket(value); }
    Endpoint() = default;
    Endpoint(const Endpoint&) = delete;
    Endpoint& operator=(const Endpoint&) = delete;
};

struct Winsock {
    Winsock() {
        WSADATA info{};
        const int result = WSAStartup(MAKEWORD(2, 2), &info);
        if (result) fail("WSAStartup", result);
    }
    ~Winsock() { WSACleanup(); }
};

bool readable(SOCKET socket, int timeoutMs) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(socket, &set);
    timeval interval{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    int result = select(0, &set, nullptr, nullptr, timeoutMs < 0 ? nullptr : &interval);
    if (result == SOCKET_ERROR) fail("select", WSAGetLastError());
    return result != 0;
}

// Pass only the log handles to the child, even when launched by the SDK
// with redirected stdin/stdout and an inheritable debugger pipe.
struct InheritedHandles {
    std::vector<unsigned char> buffer;
    LPPROC_THREAD_ATTRIBUTE_LIST attrs = nullptr;
    InheritedHandles() {
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        buffer.resize(bytes);
        attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
        if (!InitializeProcThreadAttributeList(attrs, 1, 0, &bytes))
            fail("InitializeProcThreadAttributeList", GetLastError());
    }
    ~InheritedHandles() { DeleteProcThreadAttributeList(attrs); }
};
}

struct QemuLink::State {
    Winsock winsock;
    Endpoint bus;
    Handle job;
    Handle child;

    ~State() {
        if (bus.value != INVALID_SOCKET) shutdown(bus.value, SD_BOTH);
        if (child.value) {
            // A short grace period permits a guest that is already powering
            // down to exit on its own. Only our private job can be stopped.
            if (WaitForSingleObject(child.value, 200) != WAIT_OBJECT_0) {
                TerminateJobObject(job.value, 0);
                WaitForSingleObject(child.value, 2000);
            }
        }
    }

    void start(unsigned short port) {
        job.value = CreateJobObjectW(nullptr, nullptr);
        if (!job.value) fail("CreateJobObject", GetLastError());
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
        policy.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &policy, sizeof policy))
            fail("SetInformationJobObject", GetLastError());

        SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        Handle err, nullInput;
        err.value = CreateFileW(L"qemu.log", GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
        if (err.value == INVALID_HANDLE_VALUE) fail("qemu.log", GetLastError());
        nullInput.value = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (nullInput.value == INVALID_HANDLE_VALUE) fail("NUL", GetLastError());

        InheritedHandles handles;
        HANDLE inherited[] = {err.value, nullInput.value};
        if (!UpdateProcThreadAttribute(handles.attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                       inherited, sizeof inherited, nullptr, nullptr))
            fail("UpdateProcThreadAttribute", GetLastError());
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof startup;
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        startup.StartupInfo.wShowWindow = SW_HIDE;
        startup.StartupInfo.hStdInput = nullInput.value;
        startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = err.value;
        startup.lpAttributeList = handles.attrs;
        // All paths are relative to the package root. No invocation of a
        // command shell and no quoting of user-supplied arguments.
        constexpr wchar_t exe[] = L"qemu\\qemu-system-i386.exe";
        std::wstring command = std::wstring(exe) +
            L" -L qemu/share -machine pc,accel=tcg,acpi=off,smm=off -cpu max -m 64M -smp 1"
            L" -nodefaults -display none -no-reboot -monitor none -net none"
            L" -serial file:boot.log -kernel os/vmlinuz -initrd os/doodle.cpio"
            L" -append \"mem=32M acpi=off console=ttyS0,115200 panic=-1 rdinit=/init quiet\""
            L" -device virtio-serial-pci -chardev socket,id=doodle,host=127.0.0.1,port=" +
            std::to_wstring(port) +
            L",nodelay=on -device virtserialport,chardev=doodle,name=org.doodle.bus,nr=1";
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe, command.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                            nullptr, nullptr, &startup.StartupInfo, &pi))
            fail("Iniciar qemu/qemu-system-i386.exe", GetLastError());
        Handle thread;
        thread.value = pi.hThread;
        child.value = pi.hProcess;
        if (!AssignProcessToJobObject(job.value, child.value)) {
            const DWORD code = GetLastError();
            TerminateProcess(child.value, 1);
            fail("AssignProcessToJobObject", code);
        }
        if (ResumeThread(thread.value) == DWORD(-1)) fail("ResumeThread", GetLastError());
    }
};

QemuLink::QemuLink() : state(std::make_unique<State>()) {
    Endpoint listener;
    listener.value = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener.value == INVALID_SOCKET) fail("socket", WSAGetLastError());
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener.value, reinterpret_cast<sockaddr*>(&local), sizeof local) == SOCKET_ERROR ||
        listen(listener.value, 1) == SOCKET_ERROR)
        fail("Escutar canal local", WSAGetLastError());
    int size = sizeof local;
    if (getsockname(listener.value, reinterpret_cast<sockaddr*>(&local), &size) == SOCKET_ERROR)
        fail("getsockname", WSAGetLastError());
    state->start(ntohs(local.sin_port));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!readable(listener.value, 50)) {
        if (WaitForSingleObject(state->child.value, 0) == WAIT_OBJECT_0)
            throw std::runtime_error("QEMU encerrou antes de conectar. Consulte qemu.log.");
        if (std::chrono::steady_clock::now() >= deadline)
            throw std::runtime_error("Tempo esgotado ao conectar QEMU. Consulte qemu.log.");
    }
    state->bus.value = accept(listener.value, nullptr, nullptr);
    if (state->bus.value == INVALID_SOCKET) fail("accept", WSAGetLastError());
    auto configure = [&](int level, int name, int value) {
        if (setsockopt(state->bus.value, level, name, reinterpret_cast<char*>(&value),
                       sizeof value) == SOCKET_ERROR)
            fail("setsockopt", WSAGetLastError());
    };
    configure(IPPROTO_TCP, TCP_NODELAY, 1);
    configure(SOL_SOCKET, SO_RCVTIMEO, 30000);
    configure(SOL_SOCKET, SO_SNDTIMEO, 30000);
}

QemuLink::~QemuLink() = default;

bool QemuLink::ready(int timeoutMs) { return readable(state->bus.value, timeoutMs); }

void QemuLink::read(void* dst, std::size_t n) {
    auto data = static_cast<char*>(dst);
    while (n) {
        const int got = recv(state->bus.value, data, int(std::min<std::size_t>(n, INT_MAX)), 0);
        if (got == SOCKET_ERROR) fail("Leitura QEMU", WSAGetLastError());
        if (!got) throw std::runtime_error("QEMU desconectado. Consulte boot.log e qemu.log.");
        n -= got;
        data += got;
    }
}

void QemuLink::write(const void* src, std::size_t n) {
    auto data = static_cast<const char*>(src);
    while (n) {
        const int sent = send(state->bus.value, data, int(std::min<std::size_t>(n, INT_MAX)), 0);
        if (sent == SOCKET_ERROR) fail("Escrita QEMU", WSAGetLastError());
        if (!sent) throw std::runtime_error("Falha de escrita no canal QEMU.");
        data += sent;
        n -= sent;
    }
}
