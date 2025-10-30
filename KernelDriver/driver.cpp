#include <ntddk.h>
#include "dxaccess.h"

inline void* operator new(size_t, void* ptr) { return ptr; }
inline void operator delete(void*, void*) { }
inline void operator delete(void*, unsigned __int64) { }

#define DEVICE_NAME L"\\Device\\DXComm"
#define SYMLINK_NAME L"\\DosDevices\\DXComm"

static KernelDX::SharedSurfaceManager* g_surfaceManager = nullptr;
static PDEVICE_OBJECT g_deviceObject = nullptr;

NTSTATUS createDevice(PDRIVER_OBJECT driverObject);
void deleteDevice();

NTSTATUS dispatchCreate(PDEVICE_OBJECT deviceObject, PIRP irp);
NTSTATUS dispatchClose(PDEVICE_OBJECT deviceObject, PIRP irp);
NTSTATUS dispatchDeviceControl(PDEVICE_OBJECT deviceObject, PIRP irp);
void unloadDriver(PDRIVER_OBJECT driverObject);

extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT driverObject, PUNICODE_STRING registryPath) {
    UNREFERENCED_PARAMETER(registryPath);

    driverObject->MajorFunction[IRP_MJ_CREATE] = dispatchCreate;
    driverObject->MajorFunction[IRP_MJ_CLOSE] = dispatchClose;
    driverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = dispatchDeviceControl;
    driverObject->DriverUnload = unloadDriver;

    NTSTATUS status = createDevice(driverObject);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    void* memory = ExAllocatePoolWithTag(NonPagedPool, sizeof(KernelDX::SharedSurfaceManager), 'DXCM');
    if (!memory) {
        deleteDevice();
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    g_surfaceManager = new (memory) KernelDX::SharedSurfaceManager();

    return STATUS_SUCCESS;
}

NTSTATUS createDevice(PDRIVER_OBJECT driverObject) {
    UNICODE_STRING deviceName;
    RtlInitUnicodeString(&deviceName, DEVICE_NAME);

    NTSTATUS status = IoCreateDevice(
        driverObject,
        0,
        &deviceName,
        FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN,
        FALSE,
        &g_deviceObject
    );

    if (!NT_SUCCESS(status)) {
        return status;
    }

    UNICODE_STRING symlinkName;
    RtlInitUnicodeString(&symlinkName, SYMLINK_NAME);

    status = IoCreateSymbolicLink(&symlinkName, &deviceName);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(g_deviceObject);
        g_deviceObject = nullptr;
        return status;
    }

    return STATUS_SUCCESS;
}

void deleteDevice() {
    if (g_deviceObject) {
        UNICODE_STRING symlinkName;
        RtlInitUnicodeString(&symlinkName, SYMLINK_NAME);
        IoDeleteSymbolicLink(&symlinkName);
        IoDeleteDevice(g_deviceObject);
        g_deviceObject = nullptr;
    }
}

NTSTATUS dispatchCreate(PDEVICE_OBJECT deviceObject, PIRP irp) {
    UNREFERENCED_PARAMETER(deviceObject);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

NTSTATUS dispatchClose(PDEVICE_OBJECT deviceObject, PIRP irp) {
    UNREFERENCED_PARAMETER(deviceObject);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

NTSTATUS dispatchDeviceControl(PDEVICE_OBJECT deviceObject, PIRP irp) {
    UNREFERENCED_PARAMETER(deviceObject);

    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR information = 0;

    ULONG ioControlCode = stack->Parameters.DeviceIoControl.IoControlCode;
    PVOID inputBuffer = irp->AssociatedIrp.SystemBuffer;
    ULONG inputBufferLength = stack->Parameters.DeviceIoControl.InputBufferLength;

    switch (ioControlCode) {
    case DXComm::IOCTL_REGISTER_SHARED_SURFACE:
        if (inputBufferLength >= sizeof(DXComm::RegisterSurfaceRequest) && g_surfaceManager) {
            auto request = static_cast<DXComm::RegisterSurfaceRequest*>(inputBuffer);
            status = g_surfaceManager->initialize(request->sharedHandle, request->mappedAddress);
        } else {
            status = STATUS_BUFFER_TOO_SMALL;
        }
        break;

    case DXComm::IOCTL_UNREGISTER_SHARED_SURFACE:
        if (g_surfaceManager) {
            g_surfaceManager->cleanup();
            status = STATUS_SUCCESS;
        }
        break;

    case DXComm::IOCTL_PROCESS_COMMAND:
        if (g_surfaceManager && g_surfaceManager->isInitialized()) {
            status = g_surfaceManager->processCommands();
        } else {
            status = STATUS_INVALID_DEVICE_STATE;
        }
        break;

    default:
        status = STATUS_INVALID_DEVICE_REQUEST;
        break;
    }

    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

void unloadDriver(PDRIVER_OBJECT driverObject) {
    UNREFERENCED_PARAMETER(driverObject);

    if (g_surfaceManager) {
        g_surfaceManager->cleanup();
        g_surfaceManager->~SharedSurfaceManager();
        ExFreePoolWithTag(g_surfaceManager, 'DXCM');
        g_surfaceManager = nullptr;
    }

    deleteDevice();
}
