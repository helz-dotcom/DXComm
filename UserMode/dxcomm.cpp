#include "dxcomm.h"
#include <dxgi1_2.h>
#include <cstring>
#include <cstdio>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

namespace UserDX {

DirectXCommunicator::DirectXCommunicator()
    : m_initialized(false)
    , m_device(nullptr)
    , m_context(nullptr)
    , m_sharedTexture(nullptr)
    , m_stagingTexture(nullptr)
    , m_sharedHandle(nullptr)
    , m_driverHandle(nullptr)
    , m_sharedMemory(nullptr) {
}

DirectXCommunicator::~DirectXCommunicator() {
    shutdown();
}

bool DirectXCommunicator::initialize() {
    if (m_initialized) {
        return true;
    }

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        nullptr,
        0,
        D3D11_SDK_VERSION,
        &m_device,
        nullptr,
        &m_context
    );

    if (FAILED(hr) || !m_device || !m_context) {
        return false;
    }

    if (!createSharedSurface()) {
        shutdown();
        return false;
    }

    m_initialized = true;
    return true;
}

void DirectXCommunicator::shutdown() {
    if (m_initialized) {
        destroySharedSurface();

        if (m_context) {
            m_context->Release();
            m_context = nullptr;
        }

        if (m_device) {
            m_device->Release();
            m_device = nullptr;
        }

        m_initialized = false;
    }
}

bool DirectXCommunicator::createSharedSurface() {
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = DXComm::SHARED_TEXTURE_WIDTH;
    desc.Height = DXComm::SHARED_TEXTURE_HEIGHT;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;

    HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, &m_sharedTexture);
    if (FAILED(hr) || !m_sharedTexture) {
        printf("[!] failed to create shared texture: 0x%08X\n", hr);
        return false;
    }

    IDXGIResource1* dxgiResource = nullptr;
    hr = m_sharedTexture->QueryInterface(__uuidof(IDXGIResource1), (void**)&dxgiResource);
    if (FAILED(hr)) {
        m_sharedTexture->Release();
        m_sharedTexture = nullptr;
        return false;
    }

    hr = dxgiResource->CreateSharedHandle(
        nullptr,
        DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
        nullptr,
        &m_sharedHandle
    );

    dxgiResource->Release();

    if (FAILED(hr) || !m_sharedHandle) {
        m_sharedTexture->Release();
        m_sharedTexture = nullptr;
        return false;
    }

    D3D11_TEXTURE2D_DESC stagingDesc = desc;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.BindFlags = 0;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
    stagingDesc.MiscFlags = 0;

    hr = m_device->CreateTexture2D(&stagingDesc, nullptr, &m_stagingTexture);
    if (FAILED(hr) || !m_stagingTexture) {
        CloseHandle(m_sharedHandle);
        m_sharedHandle = nullptr;
        m_sharedTexture->Release();
        m_sharedTexture = nullptr;
        return false;
    }

    return true;
}

void DirectXCommunicator::destroySharedSurface() {
    if (m_stagingTexture) {
        m_stagingTexture->Release();
        m_stagingTexture = nullptr;
    }

    if (m_sharedHandle) {
        CloseHandle(m_sharedHandle);
        m_sharedHandle = nullptr;
    }

    if (m_sharedTexture) {
        m_sharedTexture->Release();
        m_sharedTexture = nullptr;
    }
}

bool DirectXCommunicator::registerWithDriver(HANDLE driverHandle) {
    if (!m_initialized || !m_sharedHandle || !m_stagingTexture) {
        return false;
    }

    // map the staging texture to get CPU-accessible pointer
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    HRESULT hr = m_context->Map(m_stagingTexture, 0, D3D11_MAP_READ_WRITE, 0, &mapped);
    if (FAILED(hr)) {
        printf("[!] failed to map staging texture: 0x%08X\n", hr);
        return false;
    }

    printf("[+] staging texture mapped at usermode VA: %p\n", mapped.pData);

    // store pointer to mapped GPU memory
    m_sharedMemory = reinterpret_cast<DXComm::SharedMemoryLayout*>(mapped.pData);
    m_driverHandle = driverHandle;

    // zero out the shared memory
    memset(m_sharedMemory, 0, sizeof(DXComm::SharedMemoryLayout));

    DXComm::RegisterSurfaceRequest request = {};
    request.sharedHandle = reinterpret_cast<uint64_t>(m_sharedHandle);
    request.mappedAddress = reinterpret_cast<uint64_t>(mapped.pData);

    DWORD bytesReturned = 0;
    SetLastError(0);
    BOOL result = DeviceIoControl(
        driverHandle,
        DXComm::IOCTL_REGISTER_SHARED_SURFACE,
        &request,
        sizeof(request),
        nullptr,
        0,
        &bytesReturned,
        nullptr
    );

    if (!result) {
        DWORD error = GetLastError();
        printf("[!] DeviceIoControl failed with error: %lu (0x%08X)\n", error, error);
        m_context->Unmap(m_stagingTexture, 0);
        m_sharedMemory = nullptr;
        m_driverHandle = nullptr;
        return false;
    }

    // keep the staging texture mapped for kernel to access
    // it will be unmapped when unregistering or shutting down

    return true;
}

bool DirectXCommunicator::unregisterFromDriver(HANDLE driverHandle) {
    DWORD bytesReturned = 0;
    BOOL result = DeviceIoControl(
        driverHandle,
        DXComm::IOCTL_UNREGISTER_SHARED_SURFACE,
        nullptr,
        0,
        nullptr,
        0,
        &bytesReturned,
        nullptr
    );

    // unmap the staging texture
    if (m_stagingTexture && m_sharedMemory) {
        m_context->Unmap(m_stagingTexture, 0);
        m_sharedMemory = nullptr;
        m_driverHandle = nullptr;
    }

    return result != FALSE;
}

bool DirectXCommunicator::waitForResponse(DWORD timeoutMs) {
    if (!m_sharedMemory) {
        return false;
    }

    DWORD startTime = GetTickCount();

    while (GetTickCount() - startTime < timeoutMs) {
        if (m_sharedMemory->responseReady == 1) {
            m_sharedMemory->responseReady = 0;
            return true;
        }

        Sleep(1);
    }

    return false;
}

bool DirectXCommunicator::sendCommand(const DXComm::Command& cmd, DXComm::Response& resp, DWORD timeoutMs) {
    if (!m_initialized || !m_sharedMemory || !m_driverHandle) {
        return false;
    }

    // write command directly to mapped GPU memory
    m_sharedMemory->command = cmd;
    m_sharedMemory->commandReady = 1;
    m_sharedMemory->responseReady = 0;

    // trigger kernel to process the command
    DWORD bytesReturned = 0;
    BOOL result = DeviceIoControl(
        m_driverHandle,
        DXComm::IOCTL_PROCESS_COMMAND,
        nullptr,
        0,
        nullptr,
        0,
        &bytesReturned,
        nullptr
    );

    if (!result) {
        return false;
    }

    // wait for kernel to write response
    if (!waitForResponse(timeoutMs)) {
        return false;
    }

    // read response from shared memory
    resp = m_sharedMemory->response;
    return resp.status == DXComm::ResponseStatus::Success;
}

bool DirectXCommunicator::readMemory(uint64_t address, void* buffer, uint32_t size) {
    if (size > sizeof(DXComm::Response::data)) {
        return false;
    }

    DXComm::Command cmd = {};
    cmd.type = DXComm::CommandType::ReadMemory;
    cmd.targetAddress = address;
    cmd.size = size;

    DXComm::Response resp = {};
    if (!sendCommand(cmd, resp)) {
        return false;
    }

    memcpy(buffer, resp.data, size);
    return true;
}

bool DirectXCommunicator::writeMemory(uint64_t address, const void* buffer, uint32_t size) {
    if (size > sizeof(DXComm::Command::data)) {
        return false;
    }

    DXComm::Command cmd = {};
    cmd.type = DXComm::CommandType::WriteMemory;
    cmd.targetAddress = address;
    cmd.size = size;
    memcpy(cmd.data, buffer, size);

    DXComm::Response resp = {};
    return sendCommand(cmd, resp);
}

bool DirectXCommunicator::heartbeat() {
    DXComm::Command cmd = {};
    cmd.type = DXComm::CommandType::Heartbeat;

    DXComm::Response resp = {};
    return sendCommand(cmd, resp);
}

}
