#pragma once

#include <cstdint>

namespace DXComm {

constexpr uint32_t SHARED_TEXTURE_WIDTH = 4096;
constexpr uint32_t SHARED_TEXTURE_HEIGHT = 4096;
constexpr uint32_t SHARED_BUFFER_SIZE = SHARED_TEXTURE_WIDTH * SHARED_TEXTURE_HEIGHT * 4;

constexpr uint32_t IOCTL_REGISTER_SHARED_SURFACE = 0x80002000;
constexpr uint32_t IOCTL_UNREGISTER_SHARED_SURFACE = 0x80002004;
constexpr uint32_t IOCTL_PROCESS_COMMAND = 0x80002008;

enum class CommandType : uint32_t {
    None = 0,
    ReadMemory = 1,
    WriteMemory = 2,
    Heartbeat = 3
};

enum class ResponseStatus : uint32_t {
    Success = 0,
    InvalidCommand = 1,
    InvalidAddress = 2,
    AccessDenied = 3,
    InternalError = 4,
    Pending = 0xFFFFFFFF
};

#pragma pack(push, 1)

struct Command {
    CommandType type;
    uint64_t targetAddress;
    uint32_t size;
    uint32_t padding;
    uint8_t data[8192];
};

struct Response {
    ResponseStatus status;
    uint32_t bytesProcessed;
    uint8_t data[8192];
};

struct SharedMemoryLayout {
    volatile uint32_t commandReady;
    volatile uint32_t responseReady;
    Command command;
    Response response;
};

static_assert(sizeof(SharedMemoryLayout) < SHARED_BUFFER_SIZE, "SharedMemoryLayout exceeds buffer size");

#pragma pack(pop)

struct RegisterSurfaceRequest {
    uint64_t sharedHandle;
    uint64_t mappedAddress;  // usermode CPU VA of mapped texture
};

}
