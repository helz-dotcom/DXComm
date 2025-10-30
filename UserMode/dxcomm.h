#pragma once

#include <d3d11.h>
#include <dxgi.h>
#include <Windows.h>
#include "../common.h"

namespace UserDX {

class DirectXCommunicator {
public:
    DirectXCommunicator();
    ~DirectXCommunicator();

    bool initialize();
    void shutdown();

    bool registerWithDriver(HANDLE driverHandle);
    bool unregisterFromDriver(HANDLE driverHandle);

    bool sendCommand(const DXComm::Command& cmd, DXComm::Response& resp, DWORD timeoutMs = 1000);

    bool readMemory(uint64_t address, void* buffer, uint32_t size);
    bool writeMemory(uint64_t address, const void* buffer, uint32_t size);
    bool heartbeat();

    bool isInitialized() const { return m_initialized; }

private:
    bool createSharedSurface();
    void destroySharedSurface();

    bool waitForResponse(DWORD timeoutMs);

    bool m_initialized;
    ID3D11Device* m_device;
    ID3D11DeviceContext* m_context;
    ID3D11Texture2D* m_sharedTexture;
    ID3D11Texture2D* m_stagingTexture;
    HANDLE m_sharedHandle;
    HANDLE m_driverHandle;

    DXComm::SharedMemoryLayout* m_sharedMemory;  // pointer to permanently mapped GPU memory
};

}
