#pragma once

#include <ntddk.h>
#include <ntimage.h>

#ifndef UINT
typedef unsigned int UINT;
#endif

typedef UINT D3DKMT_HANDLE;
typedef UINT D3DDDI_VIDEO_PRESENT_SOURCE_ID;

typedef struct _D3DKMT_OPENRESOURCEFROMNTHANDLE {
    D3DKMT_HANDLE hDevice;
    HANDLE hNtHandle;
    UINT NumAllocations;
    D3DKMT_HANDLE* pResourceHandle;
    D3DKMT_HANDLE* pAllocationHandles;
    VOID* pPrivateRuntimeData;
    UINT PrivateRuntimeDataSize;
    VOID* pResourcePrivateDriverData;
    UINT ResourcePrivateDriverDataSize;
    VOID* pTotalPrivateDriverDataBuffer;
    UINT TotalPrivateDriverDataBufferSize;
} D3DKMT_OPENRESOURCEFROMNTHANDLE;

typedef struct _D3DDDI_ALLOCATIONINFO {
    D3DKMT_HANDLE hAllocation;
    VOID* pSystemMem;
    VOID* pPrivateDriverData;
    UINT PrivateDriverDataSize;
    D3DDDI_VIDEO_PRESENT_SOURCE_ID VidPnSourceId;
    union {
        struct {
            UINT Primary : 1;
            UINT Reserved : 31;
        };
        UINT Value;
    } Flags;
} D3DDDI_ALLOCATIONINFO;

typedef struct _D3DKMT_CREATEDEVICE {
    D3DKMT_HANDLE hAdapter;
    UINT Flags;
    D3DKMT_HANDLE hDevice;
    VOID* pCommandBuffer;
    UINT CommandBufferSize;
    D3DDDI_ALLOCATIONINFO* pAllocationList;
    UINT AllocationListSize;
    VOID* pPatchLocationList;
    UINT PatchLocationListSize;
} D3DKMT_CREATEDEVICE;

typedef struct _D3DKMT_OPENADAPTERFROMLUID {
    LUID AdapterLuid;
    D3DKMT_HANDLE hAdapter;
} D3DKMT_OPENADAPTERFROMLUID;

typedef struct _D3DKMT_CLOSEADAPTER {
    D3DKMT_HANDLE hAdapter;
} D3DKMT_CLOSEADAPTER;

typedef struct _D3DKMT_DESTROYDEVICE {
    D3DKMT_HANDLE hDevice;
} D3DKMT_DESTROYDEVICE;

typedef struct _D3DKMT_LOCK {
    D3DKMT_HANDLE hDevice;
    D3DKMT_HANDLE hAllocation;
    UINT PrivateDriverData;
    UINT NumPages;
    UINT* pPages;
    VOID* pData;
    union {
        struct {
            UINT ReadOnly : 1;
            UINT WriteOnly : 1;
            UINT DonotWait : 1;
            UINT IgnoreSync : 1;
            UINT LockEntire : 1;
            UINT DonotEvict : 1;
            UINT AcquireAperture : 1;
            UINT Discard : 1;
            UINT NoExistingReference : 1;
            UINT UseAlternateVA : 1;
            UINT IgnoreReadSync : 1;
            UINT Reserved : 21;
        };
        UINT Value;
    } Flags;
    UINT64 GpuVirtualAddress;
} D3DKMT_LOCK;

typedef struct _D3DKMT_LOCK2 {
    D3DKMT_HANDLE hDevice;
    D3DKMT_HANDLE hAllocation;
    union {
        struct {
            UINT ReadOnly : 1;
            UINT WriteOnly : 1;
            UINT DoNotWait : 1;
            UINT IgnoreSync : 1;
            UINT Reserved : 28;
        };
        UINT Value;
    } Flags;
    VOID* pData;
} D3DKMT_LOCK2;

typedef struct _D3DKMT_UNLOCK {
    D3DKMT_HANDLE hDevice;
    UINT NumAllocations;
    D3DKMT_HANDLE* phAllocations;
} D3DKMT_UNLOCK;

typedef struct _D3DKMT_UNLOCK2 {
    D3DKMT_HANDLE hDevice;
    D3DKMT_HANDLE hAllocation;
} D3DKMT_UNLOCK2;

typedef NTSTATUS(__stdcall* PFN_D3DKMTOpenAdapterFromLuid)(D3DKMT_OPENADAPTERFROMLUID*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTCloseAdapter)(D3DKMT_CLOSEADAPTER*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTCreateDevice)(D3DKMT_CREATEDEVICE*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTDestroyDevice)(D3DKMT_DESTROYDEVICE*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTOpenResourceFromNtHandle)(D3DKMT_OPENRESOURCEFROMNTHANDLE*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTLock2)(D3DKMT_LOCK2*);
typedef NTSTATUS(__stdcall* PFN_D3DKMTUnlock2)(D3DKMT_UNLOCK2*);
