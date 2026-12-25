#include "gfx/texture_init.hpp"
#include "platform/window.hpp"
#include "identity.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace gfx::detail { void NameResource(unsigned, const char *); }

struct Op {
    unsigned phase, id, w, h;
    std::string action, name;
};

static bool Replay(const std::vector<Op>& ops, bool modern) {
    using namespace gfx;
    std::unordered_map<unsigned,TextureHandle> handles;
    std::vector<unsigned char> pixels(1024*4096*4, 0x80);
    for (size_t i=0; i<ops.size(); ++i) {
        const auto& op=ops[i];
        if (op.action=="draw") {
            if (!BeginFrame()) return false;
            const uint8_t black[4]={0,0,0,128};
            Clear(true,black,true,0);
            const Vertex2D quad[]={{0,0,0,0,0,{128,128,128,128}}, {512,0,0,1,0,{128,128,128,128}},
                                   {512,480,0,1,1,{128,128,128,128}}, {0,480,0,0,1,{128,128,128,128}}};
            for (unsigned j=0;j<op.w;++j)
                Draw2D(Primitive::Quads,quad,{.texture=handles.at(65539+j%2)},{});
            EndFrame();
        } else if (op.action=="drop") {
            DestroyTexture(handles.at(op.id));
            handles.erase(op.id);
        } else if (op.action=="copy") {
            if (!UpdateTextureNow(handles.at(op.id),0,0,0,op.w,op.h,pixels.data())) return false;
        } else {
            TextureHandle handle;
            if (op.action=="target") {
                handle=CreateRenderTarget(op.w,op.h,true);
            } else if (modern && i+1<ops.size() && ops[i+1].action=="copy" && ops[i+1].id==op.id) {
                const auto& copy=ops[++i];
                const InitialMip data{copy.w,copy.h,pixels.data()};
                handle=CreateInitializedTexture({op.w,op.h},{&data,1},UploadTiming::Immediate);
            } else {
                handle=CreateTexture({op.w,op.h});
            }
            if (handle==kNullTexture || !handles.emplace(op.id,handle).second) return false;
            if (op.name!="-") detail::NameResource(handle,op.name.c_str());
        }
    }
    for (auto [id,h]:handles) DestroyTexture(h);
    return true;
}

int wmain(int argc, wchar_t** argv) {
    if (argc!=3) return 2;
    const int loops=_wtoi(argv[2]);
    if (loops<1 || loops>10000) return 2;
    std::ifstream input{std::filesystem::path(argv[1])};
    std::vector<Op> ops;
    unsigned phase=1;
    while (input>>std::ws && input.peek()!=EOF) {
        Op op;
        if (!(input>>op.phase>>op.action>>op.id>>op.w>>op.h>>op.name) ||
            op.phase!=phase || op.w>4096 || op.h>4096 || uint64_t(op.w)*op.h>4194304 ||
            (op.action!="create" && op.action!="copy" && op.action!="target" &&
             op.action!="drop" && op.action!="draw")) return 2;
        if (op.action=="draw") ++phase;
        ops.push_back(op);
    }
    if (phase!=6 || ops.back().action!="draw") return 2;
    GameSetIdentity();
    WindowConfig wc{960,540,true};
    wc.vulkan=false;
    WindowInit(wc);
    gfx::RendererConfig config;
    config.app_name="ChronicleTwo GPU stress";
    config.logical_width=512;
    config.logical_height=480;
    config.display_aspect=4.f/3;
    config.render_scale=1;
    config.prog0_meshes=true;
    config.offscreen=true;
    config.pipeline_cache="stress.cache";
    config.render_thread=gfx::RenderThreadMode::Off;
    const bool modern=std::getenv("CT_STRESS_NEW")!=nullptr;
    std::fprintf(stderr,"replay policy=%s ops=%zu loops=%d\n",modern?"new":"original",ops.size(),loops);
    const char *count=std::getenv("CT_STRESS_DEVICES");
    const int devices=count ? std::atoi(count) : 1;
    if (devices<1 || devices>1000) return 2;
    for (int d=1; d<=devices; ++d) {
        std::fprintf(stderr,"device cycle=%d\n",d);
        gfx::RendererInit(WindowHandle(),config);
        for (int i=0;i<loops;++i) {
            std::fprintf(stderr,"replay iteration=%d\n",i+1);
            if (!Replay(ops,modern)) return 3;
        }
        std::vector<uint8_t> rgba;
        uint32_t w{},h{};
        if (!gfx::ReadbackFrame(rgba,w,h) || w!=960 || h!=540) return 4;
        gfx::RendererShutdown();
    }
    WindowShutdown();
    std::fprintf(stderr,"replay complete\n");
    return 0;
}
