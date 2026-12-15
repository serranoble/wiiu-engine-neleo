// Punto de entrada de consola y Cemu. El ámbito local fuerza la destrucción del motor
// antes de retornar, para cerrar escenas, hilos, audio, GX2/SDL y recursos de ventana.

#include "Core/Engine.hpp"
#include "Scene/SceneManager.hpp"
#include "Scene/SceneMenu.hpp"
#include "Scene/SceneOptions.hpp"
#if !defined(__WIIU__) && !defined(__wiiu__)
#include "Core/Diagnostics/EngineSelfTestSuite.hpp"
#include <cstdio>
#include <cstring>
#endif
#include <memory>
#include <utility>

int main(int argc, char* argv[]) {
#if !defined(__WIIU__) && !defined(__wiiu__)
    bool runSelfTest = false;
    bool selfTestVerbose = false;
    for (int i = 1; i < argc; ++i) {
        if (argv[i] && std::strcmp(argv[i], "--selftest") == 0) {
            runSelfTest = true;
        } else if (argv[i] && std::strcmp(argv[i], "--selftest-verbose") == 0) {
            runSelfTest = true;
            selfTestVerbose = true;
        }
    }
#else
    (void)argc;
    (void)argv;
#endif

    int exitCode = 0;
    {
        auto& sceneMgr = Neleo::SceneManager::Instance();
        sceneMgr.SetHomeMenuFactory([]() {
            return std::make_unique<Neleo::SceneMenu>();
        });
        sceneMgr.SetModelsMenuFactory([]() {
            return std::make_unique<Neleo::SceneMenu>();
        });
        sceneMgr.SetOptionsSceneFactory([](std::function<void()> onBack) {
            return std::make_unique<Neleo::SceneOptions>(std::move(onBack));
        });

        Neleo::Engine engine;

        if (engine.Init()) {
#if !defined(__WIIU__) && !defined(__wiiu__)
            if (runSelfTest) {
                const auto report = Neleo::Diagnostics::EngineSelfTestSuite::RunAll();
                const uint32_t stored = (report.totalCount < Neleo::Diagnostics::EngineSelfTestReport::CAPACITY)
                                            ? report.totalCount
                                            : static_cast<uint32_t>(Neleo::Diagnostics::EngineSelfTestReport::CAPACITY);
                for (uint32_t i = 0u; i < stored; ++i) {
                    const auto& item = report.items[i];
                    if (selfTestVerbose || !item.passed) {
                        std::printf("  [%s] %s/%s: %s\n",
                                    item.passed ? "PASS" : "FAIL",
                                    item.subsystem,
                                    item.name,
                                    item.detail);
                    }
                }
                std::printf("SELF-TEST RESULT: %u/%u PASS (%u FAIL, %u DROPPED)\n",
                            report.passedCount,
                            report.totalCount,
                            report.failedCount,
                            report.droppedCount);
                std::fflush(stdout);
                exitCode = report.AllPassed() ? 0 : 1;
            } else {
                engine.Run();
            }
#else
            engine.Run();
#endif
        } else {
#if !defined(__WIIU__) && !defined(__wiiu__)
            if (runSelfTest) {
                std::fprintf(stderr, "SELF-TEST ERROR: Engine::Init() failed\n");
                std::fflush(stderr);
                exitCode = 2;
            }
#endif
        }
    }

    return exitCode;
}
