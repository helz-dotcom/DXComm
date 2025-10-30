#include <Windows.h>
#include <iostream>
#include <iomanip>
#include "dxcomm.h"

void printHex(const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; i++) {
        std::cout << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(bytes[i]) << " ";
        if ((i + 1) % 16 == 0) {
            std::cout << std::endl;
        }
    }
    if (size % 16 != 0) {
        std::cout << std::endl;
    }
    std::cout << std::dec;
}

bool runHeartbeatTest(UserDX::DirectXCommunicator& comm) {
    std::cout << "[*] running heartbeat test..." << std::endl;

    if (!comm.heartbeat()) {
        std::cout << "[!] heartbeat failed" << std::endl;
        return false;
    }

    std::cout << "[+] heartbeat successful" << std::endl;
    return true;
}

bool runSelfMemoryTest(UserDX::DirectXCommunicator& comm) {
    std::cout << "\n[*] running self memory read/write test..." << std::endl;

    uint8_t testData[64] = {};
    for (int i = 0; i < 64; i++) {
        testData[i] = static_cast<uint8_t>(i * 3 + 0x42);
    }

    std::cout << "[*] original test data:" << std::endl;
    printHex(testData, 64);

    uint64_t testAddress = reinterpret_cast<uint64_t>(testData);
    std::cout << "[*] test buffer address: 0x" << std::hex << testAddress << std::dec << std::endl;

    uint8_t readBuffer[64] = {};
    std::cout << "[*] attempting to read 64 bytes from self..." << std::endl;

    if (!comm.readMemory(testAddress, readBuffer, 64)) {
        std::cout << "[!] read failed" << std::endl;
        return false;
    }

    std::cout << "[+] read successful, received data:" << std::endl;
    printHex(readBuffer, 64);

    bool matches = memcmp(testData, readBuffer, 64) == 0;
    if (matches) {
        std::cout << "[+] read data matches original!" << std::endl;
    } else {
        std::cout << "[!] read data mismatch" << std::endl;
        return false;
    }

    uint8_t writeBuffer[32] = {};
    for (int i = 0; i < 32; i++) {
        writeBuffer[i] = static_cast<uint8_t>(0xAA + i);
    }

    uint8_t writeTarget[32] = {};
    uint64_t writeAddress = reinterpret_cast<uint64_t>(writeTarget);

    std::cout << "\n[*] attempting to write 32 bytes to self..." << std::endl;
    std::cout << "[*] write data:" << std::endl;
    printHex(writeBuffer, 32);

    if (!comm.writeMemory(writeAddress, writeBuffer, 32)) {
        std::cout << "[!] write failed" << std::endl;
        return false;
    }

    std::cout << "[+] write successful" << std::endl;
    std::cout << "[*] verifying written data:" << std::endl;
    printHex(writeTarget, 32);

    matches = memcmp(writeBuffer, writeTarget, 32) == 0;
    if (matches) {
        std::cout << "[+] written data matches!" << std::endl;
    } else {
        std::cout << "[!] written data mismatch" << std::endl;
        return false;
    }

    return true;
}

bool runPerformanceTest(UserDX::DirectXCommunicator& comm) {
    std::cout << "\n[*] running performance test..." << std::endl;

    const int iterations = 100;
    uint8_t buffer[256] = {};
    uint64_t address = reinterpret_cast<uint64_t>(buffer);

    LARGE_INTEGER frequency, start, end;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);

    for (int i = 0; i < iterations; i++) {
        if (!comm.readMemory(address, buffer, 256)) {
            std::cout << "[!] performance test failed at iteration " << i << std::endl;
            return false;
        }
    }

    QueryPerformanceCounter(&end);

    double elapsed = static_cast<double>(end.QuadPart - start.QuadPart) / frequency.QuadPart;
    double avgLatency = (elapsed * 1000.0) / iterations;

    std::cout << "[+] completed " << iterations << " read operations" << std::endl;
    std::cout << "[+] total time: " << std::fixed << std::setprecision(3) << elapsed << " seconds" << std::endl;
    std::cout << "[+] average latency: " << std::fixed << std::setprecision(3) << avgLatency << " ms" << std::endl;

    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  DXComm - DirectX Kernel Communication" << std::endl;
    std::cout << "  POC Implementation" << std::endl;
    std::cout << "========================================\n" << std::endl;

    HANDLE driverHandle = CreateFileW(
        L"\\\\.\\DXComm",
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (driverHandle == INVALID_HANDLE_VALUE) {
        std::cout << "[!] failed to open driver (error: " << GetLastError() << ")" << std::endl;
        std::cout << "[!] ensure the driver is loaded with: sc start DXComm" << std::endl;
        return 1;
    }

    std::cout << "[+] driver handle opened successfully" << std::endl;

    UserDX::DirectXCommunicator comm;

    std::cout << "[*] initializing DirectX communicator..." << std::endl;
    if (!comm.initialize()) {
        std::cout << "[!] failed to initialize DirectX" << std::endl;
        CloseHandle(driverHandle);
        return 1;
    }

    std::cout << "[+] DirectX initialized successfully" << std::endl;

    std::cout << "[*] registering shared surface with kernel driver..." << std::endl;
    if (!comm.registerWithDriver(driverHandle)) {
        std::cout << "[!] failed to register with driver" << std::endl;
        CloseHandle(driverHandle);
        return 1;
    }

    std::cout << "[+] shared surface registered successfully\n" << std::endl;

    bool allPassed = true;

    allPassed &= runHeartbeatTest(comm);
    allPassed &= runSelfMemoryTest(comm);
    allPassed &= runPerformanceTest(comm);

    std::cout << "\n========================================" << std::endl;
    if (allPassed) {
        std::cout << "[+] all tests passed!" << std::endl;
    } else {
        std::cout << "[!] some tests failed" << std::endl;
    }
    std::cout << "========================================" << std::endl;

    comm.unregisterFromDriver(driverHandle);
    CloseHandle(driverHandle);

    return allPassed ? 0 : 1;
}
