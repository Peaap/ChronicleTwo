// Only sampled by the isolated cold.fixture replay after reaching field control.
#define WIN32_LEAN_AND_MEAN
#define RECT WindowsRect
#include <windows.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <wrl/client.h>
#undef RECT
#include <cstdio>

namespace dc2::session {
void LogProcessMemory() {
    using Microsoft::WRL::ComPtr;
    PROCESS_MEMORY_COUNTERS_EX cpu{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&cpu), sizeof(cpu));
    // Count busy blocks separately from retained heap capacity. Never log,
    // allocate or call the GPU driver with the process heap locked.
    DWORD handles=0;
    GetProcessHandleCount(GetCurrentProcess(),&handles);
    auto heap=GetProcessHeap();
    PROCESS_HEAP_ENTRY block{};
    unsigned long long busy=0, blocks=0;
    if (HeapLock(heap)) {
        while (HeapWalk(heap,&block)) {
            if ((block.wFlags & PROCESS_HEAP_ENTRY_BUSY) == 0) continue;
            ++blocks;
            busy+=block.cbData;
        }
        const bool complete=GetLastError()==ERROR_NO_MORE_ITEMS;
        HeapUnlock(heap);
        if (!complete) busy=blocks=0;
    }
    // DXGI reports this process's residency across adapters, including Vulkan.
    // Never use a global GPU counter while a second client might be running.
    static ComPtr<IDXGIFactory1> factory;
    if (!factory) CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    unsigned long long local=0, shared=0;
    unsigned adapters=0;
    for (UINT i=0; factory; ++i) {
        ComPtr<IDXGIAdapter1> device;
        if (FAILED(factory->EnumAdapters1(i,&device))) break;
        ComPtr<IDXGIAdapter3> adapter;
        if (FAILED(device.As(&adapter))) continue;
        DXGI_QUERY_VIDEO_MEMORY_INFO a{}, b{};
        if (SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&a)) &&
            SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,&b))) {
            local+=a.CurrentUsage;
            shared+=b.CurrentUsage;
            ++adapters;
        }
    }
    std::fprintf(stderr,"campaign-memory private=%zu resident=%zu gpu=%llu shared=%llu adapters=%u "
                 "busy=%llu blocks=%llu handles=%lu\n",
                 cpu.PrivateUsage,cpu.WorkingSetSize,local,shared,adapters,busy,blocks,handles);
}
}
