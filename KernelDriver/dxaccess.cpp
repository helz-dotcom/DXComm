#include "dxaccess.h"
#include "d3dkmt.h"

#ifndef IMAGE_DIRECTORY_ENTRY_EXPORT
#define IMAGE_DIRECTORY_ENTRY_EXPORT 0
#endif

typedef enum _SYSTEM_INFORMATION_CLASS {
    SystemModuleInformation = 11
} SYSTEM_INFORMATION_CLASS;

extern "C" {
    NTSTATUS NTAPI ZwQuerySystemInformation(
        ULONG SystemInformationClass,
        PVOID SystemInformation,
        ULONG SystemInformationLength,
        PULONG ReturnLength
    );

    NTSTATUS NTAPI ZwDuplicateObject(
        HANDLE SourceProcessHandle,
        HANDLE SourceHandle,
        HANDLE TargetProcessHandle,
        PHANDLE TargetHandle,
        ACCESS_MASK DesiredAccess,
        ULONG HandleAttributes,
        ULONG Options
    );
}

namespace KernelDX {

struct D3DKMTFunctions {
    PFN_D3DKMTOpenAdapterFromLuid openAdapterFromLuid;
    PFN_D3DKMTCloseAdapter closeAdapter;
    PFN_D3DKMTCreateDevice createDevice;
    PFN_D3DKMTDestroyDevice destroyDevice;
    PFN_D3DKMTOpenResourceFromNtHandle openResourceFromNtHandle;
    PFN_D3DKMTLock2 lock2;
    PFN_D3DKMTUnlock2 unlock2;
};

static D3DKMTFunctions g_d3dkmt = {};
static bool g_functionsResolved = false;

PVOID getModuleBase(const char* moduleName) {
    PVOID moduleBase = nullptr;
    ULONG size = 0;

    ZwQuerySystemInformation((ULONG)SystemModuleInformation, nullptr, 0, &size);

    if (size == 0) {
        return nullptr;
    }

    PVOID buffer = ExAllocatePoolWithTag(NonPagedPool, size, 'DXCM');
    if (!buffer) {
        return nullptr;
    }

    NTSTATUS status = ZwQuerySystemInformation((ULONG)SystemModuleInformation, buffer, size, &size);
    if (!NT_SUCCESS(status)) {
        ExFreePoolWithTag(buffer, 'DXCM');
        return nullptr;
    }

    typedef struct _RTL_PROCESS_MODULE_INFORMATION {
        HANDLE Section;
        PVOID MappedBase;
        PVOID ImageBase;
        ULONG ImageSize;
        ULONG Flags;
        USHORT LoadOrderIndex;
        USHORT InitOrderIndex;
        USHORT LoadCount;
        USHORT OffsetToFileName;
        UCHAR FullPathName[256];
    } RTL_PROCESS_MODULE_INFORMATION, * PRTL_PROCESS_MODULE_INFORMATION;

    typedef struct _RTL_PROCESS_MODULES {
        ULONG NumberOfModules;
        RTL_PROCESS_MODULE_INFORMATION Modules[1];
    } RTL_PROCESS_MODULES, * PRTL_PROCESS_MODULES;

    PRTL_PROCESS_MODULES modules = (PRTL_PROCESS_MODULES)buffer;

    for (ULONG i = 0; i < modules->NumberOfModules; i++) {
        char* currentName = (char*)modules->Modules[i].FullPathName + modules->Modules[i].OffsetToFileName;

        if (_stricmp(currentName, moduleName) == 0) {
            moduleBase = modules->Modules[i].ImageBase;
            break;
        }
    }

    ExFreePoolWithTag(buffer, 'DXCM');
    return moduleBase;
}

PVOID getProcAddress(PVOID moduleBase, const char* procName) {
    if (!moduleBase) {
        return nullptr;
    }

    PIMAGE_DOS_HEADER dosHeader = (PIMAGE_DOS_HEADER)moduleBase;
    if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE) {
        return nullptr;
    }

    PIMAGE_NT_HEADERS64 ntHeaders = (PIMAGE_NT_HEADERS64)((UCHAR*)moduleBase + dosHeader->e_lfanew);
    if (ntHeaders->Signature != IMAGE_NT_SIGNATURE) {
        return nullptr;
    }

    PIMAGE_EXPORT_DIRECTORY exportDir = (PIMAGE_EXPORT_DIRECTORY)((UCHAR*)moduleBase +
        ntHeaders->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);

    ULONG* functions = (ULONG*)((UCHAR*)moduleBase + exportDir->AddressOfFunctions);
    ULONG* names = (ULONG*)((UCHAR*)moduleBase + exportDir->AddressOfNames);
    USHORT* ordinals = (USHORT*)((UCHAR*)moduleBase + exportDir->AddressOfNameOrdinals);

    for (ULONG i = 0; i < exportDir->NumberOfNames; i++) {
        char* currentName = (char*)moduleBase + names[i];
        if (strcmp(currentName, procName) == 0) {
            return (UCHAR*)moduleBase + functions[ordinals[i]];
        }
    }

    return nullptr;
}

NTSTATUS initializeD3DKMTFunctions() {
    if (g_functionsResolved) {
        return STATUS_SUCCESS;
    }

    const char* moduleNames[] = { "win32kbase.sys", "win32kfull.sys", "win32k.sys", "dxgkrnl.sys" };
    PVOID moduleBase = nullptr;
    const char* foundModule = nullptr;

    for (int i = 0; i < 4; i++) {
        moduleBase = getModuleBase(moduleNames[i]);
        if (moduleBase) {
            foundModule = moduleNames[i];
            break;
        }
    }

    if (!moduleBase) {
        return STATUS_DRIVER_UNABLE_TO_LOAD;
    }

    g_d3dkmt.openAdapterFromLuid = (PFN_D3DKMTOpenAdapterFromLuid)getProcAddress(moduleBase, "D3DKMTOpenAdapterFromLuid");
    g_d3dkmt.closeAdapter = (PFN_D3DKMTCloseAdapter)getProcAddress(moduleBase, "D3DKMTCloseAdapter");
    g_d3dkmt.createDevice = (PFN_D3DKMTCreateDevice)getProcAddress(moduleBase, "D3DKMTCreateDevice");
    g_d3dkmt.destroyDevice = (PFN_D3DKMTDestroyDevice)getProcAddress(moduleBase, "D3DKMTDestroyDevice");
    g_d3dkmt.openResourceFromNtHandle = (PFN_D3DKMTOpenResourceFromNtHandle)getProcAddress(moduleBase, "D3DKMTOpenResourceFromNtHandle");
    g_d3dkmt.lock2 = (PFN_D3DKMTLock2)getProcAddress(moduleBase, "D3DKMTLock2");
    g_d3dkmt.unlock2 = (PFN_D3DKMTUnlock2)getProcAddress(moduleBase, "D3DKMTUnlock2");

    if (!g_d3dkmt.openAdapterFromLuid || !g_d3dkmt.createDevice ||
        !g_d3dkmt.openResourceFromNtHandle || !g_d3dkmt.lock2) {
        RtlZeroMemory(&g_d3dkmt, sizeof(g_d3dkmt));
        return STATUS_PROCEDURE_NOT_FOUND;
    }

    g_functionsResolved = true;
    return STATUS_SUCCESS;
}

void cleanupD3DKMTFunctions() {
    RtlZeroMemory(&g_d3dkmt, sizeof(g_d3dkmt));
    g_functionsResolved = false;
}

SharedSurfaceManager::SharedSurfaceManager()
    : m_initialized(false)
    , m_mappedAddress(nullptr)
    , m_mappedSize(0)
    , m_sectionObject(nullptr)
    , m_systemHandle(nullptr) {
}

SharedSurfaceManager::~SharedSurfaceManager() {
    cleanup();
}

NTSTATUS SharedSurfaceManager::initialize(uint64_t sharedHandle, uint64_t mappedAddress) {
    if (m_initialized) {
        return STATUS_ALREADY_REGISTERED;
    }

    NTSTATUS status = mapSharedSurface(sharedHandle, mappedAddress);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    m_initialized = true;
    return STATUS_SUCCESS;
}

void SharedSurfaceManager::cleanup() {
    if (m_initialized) {
        unmapSharedSurface();
        m_initialized = false;
    }
}

NTSTATUS SharedSurfaceManager::mapSharedSurface(uint64_t sharedHandle, uint64_t mappedAddress) {
    if (!mappedAddress) {
        return STATUS_INVALID_PARAMETER;
    }

    m_mappedAddress = (PVOID)mappedAddress;
    m_mappedSize = DXComm::SHARED_BUFFER_SIZE;
    m_sectionObject = nullptr;
    m_systemHandle = (HANDLE)sharedHandle;

    return STATUS_SUCCESS;
}

void SharedSurfaceManager::unmapSharedSurface() {
    m_mappedAddress = nullptr;
    m_sectionObject = nullptr;
    m_systemHandle = nullptr;
    m_mappedSize = 0;
}

NTSTATUS SharedSurfaceManager::processCommands() {
    if (!m_initialized || !m_mappedAddress) {
        return STATUS_INVALID_DEVICE_STATE;
    }

    auto layout = getLayout();

    if (InterlockedCompareExchange((volatile LONG*)&layout->commandReady, 0, 1) != 1) {
        return STATUS_NO_MORE_ENTRIES;
    }

    DXComm::Response response = {};
    NTSTATUS status = STATUS_SUCCESS;

    switch (layout->command.type) {
    case DXComm::CommandType::ReadMemory:
        status = handleReadMemory(layout->command, response);
        break;
    case DXComm::CommandType::WriteMemory:
        status = handleWriteMemory(layout->command, response);
        break;
    case DXComm::CommandType::Heartbeat:
        status = handleHeartbeat(layout->command, response);
        break;
    default:
        response.status = DXComm::ResponseStatus::InvalidCommand;
        break;
    }

    layout->response = response;
    InterlockedExchange((volatile LONG*)&layout->responseReady, 1);

    return status;
}

NTSTATUS SharedSurfaceManager::handleReadMemory(const DXComm::Command& cmd, DXComm::Response& resp) {
    if (cmd.size > sizeof(resp.data)) {
        resp.status = DXComm::ResponseStatus::InvalidCommand;
        return STATUS_BUFFER_TOO_SMALL;
    }

    __try {
        RtlCopyMemory(resp.data, reinterpret_cast<void*>(cmd.targetAddress), cmd.size);
        resp.status = DXComm::ResponseStatus::Success;
        resp.bytesProcessed = cmd.size;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        resp.status = DXComm::ResponseStatus::AccessDenied;
        resp.bytesProcessed = 0;
    }

    return STATUS_SUCCESS;
}

NTSTATUS SharedSurfaceManager::handleWriteMemory(const DXComm::Command& cmd, DXComm::Response& resp) {
    if (cmd.size > sizeof(cmd.data)) {
        resp.status = DXComm::ResponseStatus::InvalidCommand;
        return STATUS_BUFFER_TOO_SMALL;
    }

    __try {
        RtlCopyMemory(reinterpret_cast<void*>(cmd.targetAddress), cmd.data, cmd.size);
        resp.status = DXComm::ResponseStatus::Success;
        resp.bytesProcessed = cmd.size;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        resp.status = DXComm::ResponseStatus::AccessDenied;
        resp.bytesProcessed = 0;
    }

    return STATUS_SUCCESS;
}

NTSTATUS SharedSurfaceManager::handleHeartbeat(const DXComm::Command& cmd, DXComm::Response& resp) {
    resp.status = DXComm::ResponseStatus::Success;
    resp.bytesProcessed = 0;
    return STATUS_SUCCESS;
}

}
