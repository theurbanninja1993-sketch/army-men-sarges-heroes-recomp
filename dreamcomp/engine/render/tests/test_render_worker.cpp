#include "dream/render/render_worker.h"
#include "doctest.h"

#include <stdexcept>

namespace {
using dream::render::RenderWorker;

TEST_CASE("render worker keeps one thread and follows the caller's floating-point mode") {
    namespace fp = dream::fenv;
    struct Restore {
        fp::Mode saved = fp::current();
        ~Restore() { fp::apply(saved); }
    } restore;
    RenderWorker<std::pair<std::thread::id, fp::Mode>> worker;
    REQUIRE(worker.start());
    auto read = [] { return std::pair{std::this_thread::get_id(), fp::current()}; };
    const auto id = worker.schedule(read).get().first;
    CHECK(id != std::this_thread::get_id());
    for (unsigned i = 0; i < 64; ++i) {
        const auto mode = fp::from_fpscr(i % 2 ? fp::kKatanaDefaultFpscr : 0);
        fp::apply(mode);
        REQUIRE(worker.start());
        const auto result = worker.schedule(read).get();
        CHECK(result.first == id);
        CHECK(result.second == mode);
    }
}

TEST_CASE("render worker delivers errors and accepts the next frame") {
    RenderWorker<bool> worker;
    REQUIRE(worker.start());
    auto failure = worker.schedule([]() -> bool { throw std::runtime_error("failed draw"); });
    CHECK_THROWS_AS(failure.get(), std::runtime_error);
    CHECK(worker.schedule([] { return true; }).get());
}

TEST_CASE("render worker finishes the last frame before borrowed inputs go away") {
    unsigned draws = 0;
    std::future<unsigned> pending;
    {
        RenderWorker<unsigned> worker;
        REQUIRE(worker.start());
        pending = worker.schedule([&] { return ++draws; });
    }
    CHECK(draws == 1);
    CHECK(pending.get() == 1);
}
}  // namespace
