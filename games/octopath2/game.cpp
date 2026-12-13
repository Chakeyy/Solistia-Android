// Octopath Traveler II (0100A3501946E000, Base 1.0.0, BID 65619A04B8A04B10):
// Game-specific metadata, diagnostics, and clean initial mobile NVN runtime defaults.
// Engine: Unreal Engine 4.27.2 (codename Majesty) on pure NVN (NintendoSDK 12.3.2.0),
// precompiled NVN/GLSLC Maxwell shaders in Majesty-Switch.pak (Engine/GlobalShaderCache-SF_GLSL_SWITCH.bin + .uexp),
// subsdk0 = multimedia.nss (skipped; movie::* handled natively by hle_movie.cpp),
// audio via CRIWARE Atom (HCA 48 kHz) -> nn::audio AudioRenderer (DFC).
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <nx/game.h>
#include <nx/runtime.h>

#include "platform.h"

namespace nx {

const game::Info game::kInfo = {
    "octopath2",
    "Octopath Traveler II",
    0x0100A3501946E000ull,
    "io.github.octopath2recomp",
    "private/octopath2",
    0x5000000 /* main.npdm META +0x14: 80 MiB system resource (SDK 12.3.2.0) */,
    "65619A04B8A04B10" /* Base 1.0.0 */
};

static constexpr const char* kPerfBuildTag = "v0.2.2-beta";

namespace {

// Forward guest stderr assertion messages to nx.log before calling the real fputs.
void fputs_logged(CPU& c) {
    static const uint64_t real = find_symbol("fputs");
    const char* s = reinterpret_cast<const char*>(c.x[0]);
    if (s) {
        std::string line(s, strnlen(s, 1024));
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
        log("[guest fputs] %s", line.c_str());
    }
    if (real) call(c, real);
    else c.x[0] = 0;
}

// Log UE4 guest thread names (first 64) then forward to sdk.nso's real nn::os::SetThreadName.
void set_thread_name_logged(CPU& c) {
    static const uint64_t real = find_symbol("_ZN2nn2os13SetThreadNameEPNS0_10ThreadTypeEPKc");
    static std::atomic<uint32_t> n{0};
    const char* name = reinterpret_cast<const char*>(c.x[1]);
    if (name && n.fetch_add(1, std::memory_order_relaxed) < 64) {
        char buf[64] = {};
        std::strncpy(buf, name, sizeof(buf) - 1);
        log("[thread-name] type=%llx name=%s", (unsigned long long)c.x[0], buf);
    }
    if (real) call(c, real);
}

}  // namespace

NX_HLE("fputs", fputs_logged);
NX_HLE("_ZN2nn2os13SetThreadNameEPNS0_10ThreadTypeEPKc", set_thread_name_logged);

void game::after_init() {
    game::renderer_start();
#if defined(_WIN32)
    if (!std::getenv("NX_GAME_LANGUAGES")) _putenv_s("NX_GAME_LANGUAGES", "en-us ja fr de it es ko zh-hans zh-hant");
#else
    setenv("NX_GAME_LANGUAGES", "en-us ja fr de it es ko zh-hans zh-hant", 0);
#endif
    // Keep native Switch UE4 texture streaming pool (explicitly disabling LimitPoolSizeToVRAM so
    // FSwitchPageCache's pre-committed VAMM never starves streamed trees/world map down to 32x32/64x64 mips),
    // and unlock UE4's hardcoded 30 fps Switch DeviceProfile when NX_FPS_CAP is 0 (MAX) or > 30 so host
    // pace_present() handles exact pacing.
    std::string cap_str;
    if (const char* e = std::getenv("NX_FPS_CAP"); e && *e) cap_str = e;
    else cap_str = plat::setting("NX_FPS_CAP");
    const bool has_cap = !cap_str.empty();
    const int fps_cap = has_cap ? std::atoi(cap_str.c_str()) : 30;
    const bool unlock_fps = has_cap && (fps_cap == 0 || fps_cap > 30);

    int opt_pool_mb = 0;
    if (const char* e = std::getenv("NX_UE4_STREAM_POOL_MB"); e && *e) {
        int v = std::atoi(e);
        if (v >= 128 && v <= 2048) opt_pool_mb = v;
    }

    std::string eng_ini =
        "[SystemSettings]\n"
        "r.Streaming.LimitPoolSizeToVRAM=0\n";
    if (opt_pool_mb > 0) {
        eng_ini += "r.Streaming.PoolSize=" + std::to_string(opt_pool_mb) + "\n";
    }
    if (unlock_fps) {
        const int sync_interval = (fps_cap == 0) ? 0 : 1;
        const std::string si = std::to_string(sync_interval);
        eng_ini +=
            "r.VSync=0\n"
            "rhi.SyncInterval=" + si + "\n"
            "t.MaxFPS=0\n";
        std::string dp_ini =
            "[Switch DeviceProfile]\n"
            "-CVars=t.MaxFPS=30\n"
            "-CVars=rhi.syncinterval=2\n"
            "+CVars=t.MaxFPS=0\n"
            "+CVars=rhi.syncinterval=" + si + "\n"
            "+CVars=r.VSync=0\n\n"
            "[SwitchHandheld DeviceProfile]\n"
            "-CVars=t.MaxFPS=30\n"
            "-CVars=rhi.syncinterval=2\n"
            "+CVars=t.MaxFPS=0\n"
            "+CVars=rhi.syncinterval=" + si + "\n"
            "+CVars=r.VSync=0\n\n"
            "[SwitchConsole DeviceProfile]\n"
            "-CVars=t.MaxFPS=30\n"
            "-CVars=rhi.syncinterval=2\n"
            "+CVars=t.MaxFPS=0\n"
            "+CVars=rhi.syncinterval=" + si + "\n"
            "+CVars=r.VSync=0\n";
        std::string gus_ini =
            "[/Script/Engine.GameUserSettings]\n"
            "bUseVSync=False\n"
            "FrameRateLimit=0.000000\n";
        add_virtual_file("Majesty/Config/UserDeviceProfiles.ini", std::move(dp_ini));
        add_virtual_file("Majesty/Config/UserGameUserSettings.ini", std::move(gus_ini));
        log("octopath2: unlocked UE4 FPS via virtual User*.ini (NX_FPS_CAP=%d, rhi.syncinterval=%d, LimitPoolSizeToVRAM=0%s)",
            fps_cap, sync_interval, opt_pool_mb ? ", custom StreamPool" : "");
    } else {
        log("octopath2: virtual UserEngine.ini active (LimitPoolSizeToVRAM=0%s)",
            opt_pool_mb ? ", custom StreamPool" : "");
    }
    eng_ini +=
        "\n[/Script/Engine.GarbageCollectionSettings]\n"
        "gc.TimeBetweenPurgingPendingKillObjects=20.0\n";
    add_virtual_file("Majesty/Config/UserEngine.ini", std::move(eng_ini));
}

void game::renderer_start() {
    static std::atomic<bool> started{false};
    if (started.exchange(true)) return;
    const char* gfx_preset = std::getenv("GRAPHICS");
    log("octopath2 build: %s (GRAPHICS=%s; fix GRAPHICS preset export, full-res UE4 texture streaming, 60/MAX FPS, redesigned touch controls, Android 10 & rendering fixes)",
        kPerfBuildTag, (gfx_preset && *gfx_preset) ? gfx_preset : "unset");
#if defined(__ANDROID__)
    setenv("NX_CLEARS_V2", "1", 0);
    setenv("NX_LOAD_CLEAR", "0", 0);
    // Keep D32_SFLOAT_S8_UINT (NX_D24S8=0): UE4 uses Reverse-Z depth precision.
    setenv("NX_D24S8", "0", 0);
    // Note: Native B10G11R11_UFLOAT (nvn_caps.cpp) and Mali Valhall SPIR-V optimizations (NX_MALI_SPIRV_OPT,
    // NX_MALI_EARLY_TESTS, NX_MALI_FP16_POSTFX in nvn_spirv_patch.cpp) default ON for Mali after Vulkan init
    // so they never leak onto Samsung Xclipse or Qualcomm Adreno.
    setenv("NX_MALI_CAS", "2", 0);
    setenv("NX_SKIP_FXAA", "1", 0);
    // Skip useless GPU->CPU compute write-backs (0% words changed across entire game; GPU->GPU reads stay in g_regions).
    setenv("NX_EXP_NO_WB", "1", 0);
    // Decorate VS Position with Invariant so multi-pass depth prepass/shadow/GBuffer draws match bit-for-bit on Mali.
    setenv("NX_INVARIANT", "1", 0);
    // Keep zero-overhead ref-counted per-incarnation texture pool snapshots enabled.
    setenv("NX_POOL_SNAPSHOT", "1", 0);
    // UE4's nnMain (0x50) spawns the real GameThread (0x52) + RenderThread + AsyncLoadingThread and sleeps in WaitThread.
    // Do not trap UE4's GameThread and loading threads on Little A55 cores while Big A76 CPU 6 sits idle.
    setenv("NX_WORKER_LITTLE", "0", 0);
    // Lightweight submit-only GPU timestamps (feeds MediaTek ADPF gpu_busy_last_frame_ns() + L0 trace pass timing).
    setenv("NX_GPU_PROFILE", "3", 0);
    // Keep RAM footprint lean on 7.5 GB Android devices so background apps stay alive.
    setenv("NX_BUFFER_CACHE_MB", "48", 0);
    setenv("NX_CMD_BUDGET_MB", "64", 0);
    setenv("NX_IMAGE_VRAM_MB", "300", 0);
#endif
}

void game::first_frame() {
    log("octopath2: first frame presented!");
}

}  // namespace nx
