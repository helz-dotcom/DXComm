#pragma once

#include <ntddk.h>
#include "../common.h"

namespace KernelDX {

class SharedSurfaceManager {
public:
    SharedSurfaceManager();
    ~SharedSurfaceManager();

    NTSTATUS initialize(uint64_t sharedHandle, uint64_t mappedAddress);
    void cleanup();

    NTSTATUS processCommands();

    bool isInitialized() const { return m_initialized; }

private:
    NTSTATUS mapSharedSurface(uint64_t sharedHandle, uint64_t mappedAddress);
    void unmapSharedSurface();

    NTSTATUS handleReadMemory(const DXComm::Command& cmd, DXComm::Response& resp);
    NTSTATUS handleWriteMemory(const DXComm::Command& cmd, DXComm::Response& resp);
    NTSTATUS handleHeartbeat(const DXComm::Command& cmd, DXComm::Response& resp);

    bool m_initialized;
    void* m_mappedAddress;
    size_t m_mappedSize;
    void* m_sectionObject;
    HANDLE m_systemHandle;

    DXComm::SharedMemoryLayout* getLayout() {
        return reinterpret_cast<DXComm::SharedMemoryLayout*>(m_mappedAddress);
    }
};

NTSTATUS initializeD3DKMTFunctions();
void cleanupD3DKMTFunctions();

}
