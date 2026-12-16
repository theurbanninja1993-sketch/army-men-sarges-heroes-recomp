// Harness implementation of the emitted-code ABI: a function table, direct calls, and hard
// failures for anything that needs the real runtime (exceptions, interrupts, untranslated code).
#include <algorithm>
#include <bit>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "dream/runtime/sh4/abi.h"
#ifdef DREAM_DEV_INTERPRETER
#include "dream/runtime/devinterp/replay.h"
#endif
#include <exception>

#include "dream/runtime/sh4/ops.h"

#if defined(DREAM_GUEST_RETURNS) && !defined(DREAM_PLAIN_INDIRECT_DISPATCH) && !defined(DREAM_IOS_REGIONS)
#error "Deferred guest returns require a plain-dispatch runtime"
#endif

namespace dream::sh4 {
namespace {

#ifdef DREAM_IOS_REGIONS
// Both images share guest addresses. Only swap the active table between boots.
bool pal_table = false;
std::vector<FunctionEntry>& table(bool pal = pal_table) {
    static std::vector<FunctionEntry> tables[2];
    return tables[pal];
}
#else
std::vector<FunctionEntry>& table() {
    static std::vector<FunctionEntry> t;
    return t;
}
#endif

std::string hex(std::uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%08x", v);
    return buf;
}

}  // namespace

namespace {
// A direct-mapped cache in front of find_function. The guest calls through registers relentlessly
// -- 5.9 million times a guest second on Crazy Taxi, one every 34 guest cycles -- and each one was
// a binary search over a few thousand entries followed by a short scan.
//
// Only unambiguous addresses go in, and that is what makes it safe. find_function is not a pure
// function of the address: where a title installs an overlay, several entries share one address and
// the right one is chosen by reading a signature out of guest memory, so the answer there changes
// during the run. register_functions sorts signed entries *before* the unsigned one at the same
// address, so an address whose first entry is unsigned has no overlay at all and its answer is a
// property of the table alone. Those are cached; everything else takes the slow path every time,
// exactly as before.
constexpr std::size_t kFnCacheSize = 1u << 12;
struct FnCacheEntry {
    std::uint32_t phys;
    GuestFn fn;  // null means the slot is empty; only hits are cached
};
FnCacheEntry g_fn_cache[kFnCacheSize]{};
#ifdef DREAM_GUEST_RETURNS
// Only cache interior labels in a translation with no overlays. A signature
// anywhere in the table can change which overlapping range wins a lookup.
struct ResumeSlot { std::uint32_t phys; ResumeFn fn; };
ResumeSlot g_resume_cache[256]{};
bool has_overlays = false;
void refresh_overlay_state() noexcept {
    const auto& active = table();
    has_overlays = std::any_of(active.begin(), active.end(), [](const auto& e) {
        return e.signature != nullptr;
    });
}
#endif

inline std::size_t fn_cache_slot(std::uint32_t phys) noexcept {
    return (phys >> 1) & (kFnCacheSize - 1);  // guest instructions are two-byte aligned
}

// Anything that can change what find_function would answer has to empty this, or a run would keep
// using a translation that is no longer the right one.
void flush_fn_cache() noexcept {
#ifdef DREAM_GUEST_RETURNS
    for (auto& slot : g_resume_cache) slot = {};
#endif
    for (auto& e : g_fn_cache) {
        e.phys = 0;
        e.fn = nullptr;
    }
}

}  // namespace

static void append_entries(std::vector<FunctionEntry>& t, const FunctionEntry* entries, std::size_t count) noexcept {
    flush_fn_cache();
    // Keyed by physical address so every RAM alias (P0/P1/P2/P3) of an entry resolves in O(log n).
    for (std::size_t i = 0; i < count; ++i)
        t.push_back(FunctionEntry{entries[i].address & 0x1FFFFFFFu, entries[i].fn,
                                  entries[i].signature, entries[i].signature_words,
                                  entries[i].end ? entries[i].end & 0x1FFFFFFFu : 0u,
                                  entries[i].resume});
#ifdef DREAM_GUEST_RETURNS
    refresh_overlay_state();
#endif
    // Signed (overlay) entries sort before the unconditional one at the same address.
    std::sort(t.begin(), t.end(), [](const FunctionEntry& a, const FunctionEntry& b) {
        if (a.address != b.address)
            return a.address < b.address;
        return (a.signature != nullptr) > (b.signature != nullptr);
    });
}

#ifdef DREAM_IOS_REGIONS
void select_pal_table(bool pal) noexcept {
    flush_fn_cache();
    pal_table = pal;
#ifdef DREAM_GUEST_RETURNS
    refresh_overlay_state();
#endif
}
void register_pal_functions(const FunctionEntry* entries, std::size_t count) noexcept {
    append_entries(table(true), entries, count);
}
#endif

void register_functions(const FunctionEntry* entries, std::size_t count) noexcept {
#ifdef DREAM_IOS_REGIONS
    append_entries(table(false), entries, count);
#else
    append_entries(table(), entries, count);
#endif
}

namespace {
std::uint32_t g_interp_lo = 0, g_interp_hi = 0;
// Individually hidden functions, in addition to the range. A contiguous range can say "somewhere
// between here and there", which is enough to find a neighbourhood and no more; isolating a bug to
// the function that holds it needs to hide an arbitrary subset, so that a set can be shrunk until
// removing any one member brings the fault back.
std::vector<std::pair<std::uint32_t, std::uint32_t>> g_interp_set;

bool interpreted(std::uint32_t phys) noexcept {
    if (g_interp_lo != g_interp_hi && phys >= g_interp_lo && phys < g_interp_hi)
        return true;
    // Each entry is a whole function, not just its first address: a range hides everything inside
    // a function, including the resume points a non-local return lands on, and a set has to mean
    // the same thing or the two do not answer the same question.
    auto it =
        std::upper_bound(g_interp_set.begin(), g_interp_set.end(), phys,
                         [](std::uint32_t a, const std::pair<std::uint32_t, std::uint32_t>& e) {
                             return a < e.first;
                         });
    if (it == g_interp_set.begin())
        return false;
    --it;
    return phys < it->second;
}
}  // namespace

ReplayScope::ReplayScope(std::uint32_t fn_address, std::uint32_t assumed_mode) noexcept
    : fn_(fn_address), assumed_(assumed_mode), uncaught_(std::uncaught_exceptions()) {
#ifdef DREAM_DEV_INTERPRETER
    if (auto* r = ::dream::devinterp::replay())
        r->enter(fn_, assumed_);
#endif
}

ReplayScope::~ReplayScope() {
#ifdef DREAM_DEV_INTERPRETER
    // A non-local return unwinds through here. Running the interpreter while an exception is in
    // flight would be a second control transfer on top of the first, so the call is abandoned.
    if (std::uncaught_exceptions() != uncaught_)
        return;
    if (auto* r = ::dream::devinterp::replay())
        r->exit(fn_);
#endif
}

void set_interpret_range(std::uint32_t lo, std::uint32_t hi) noexcept {
    g_interp_lo = lo & 0x1FFFFFFFu;
    g_interp_hi = hi & 0x1FFFFFFFu;
    flush_fn_cache();  // hiding a function changes what find_function answers for it
}

void set_interpret_functions(const std::vector<std::pair<std::uint32_t, std::uint32_t>>& fns) {
    g_interp_set.clear();
    g_interp_set.reserve(fns.size());
    for (const auto& [lo, hi] : fns)
        if (hi > lo)
            g_interp_set.push_back({lo & 0x1FFFFFFFu, hi & 0x1FFFFFFFu});
    std::sort(g_interp_set.begin(), g_interp_set.end());
    flush_fn_cache();  // same reason as the range above
}

namespace {
bool signature_matches(const FunctionEntry& entry, ::dream::Memory& memory, std::uint32_t address) {
    const auto offset = address & 0x00ffffffu;
    const auto bytes = static_cast<std::uint64_t>(entry.signature_words) * 2;
    // Check the complete current body on every dispatch. RAM mirrors are contiguous only
    // to the end of the 16 MiB backing; other memory implementations retain accessor reads.
    if constexpr (std::endian::native == std::endian::little) {
        if (memory.fast_ram && ::dream::Memory::is_ram(address) &&
            bytes <= 0x01000000u - offset)
            return std::memcmp(memory.fast_ram + offset, entry.signature,
                               static_cast<std::size_t>(bytes)) == 0;
    }
    for (std::uint32_t i = 0; i < entry.signature_words; ++i)
        if (memory.read16(address + 2 * i) != entry.signature[i])
            return false;
    return true;
}
}  // namespace

GuestFn find_function(std::uint32_t address, ::dream::Memory* m) noexcept {
    const std::uint32_t phys = address & 0x1FFFFFFFu;
    FnCacheEntry& slot = g_fn_cache[fn_cache_slot(phys)];
    if (slot.fn != nullptr && slot.phys == phys)
        return slot.fn;
    const auto& t = table();
    if (interpreted(phys))
        return nullptr;
    auto it =
        std::lower_bound(t.begin(), t.end(), phys,
                         [](const FunctionEntry& e, std::uint32_t a) { return e.address < a; });
    for (; it != t.end() && it->address == phys; ++it) {
        if (!it->signature) {
            // Reached only when no signed entry precedes it at this address, so this answer cannot
            // change while the table and the interpret set stand.
            slot.phys = phys;
            slot.fn = it->fn;
            return it->fn;
        }
        if (!m)
            continue;
        if (signature_matches(*it, *m, address))
            return it->fn;
    }
    return nullptr;
}

namespace {
Hooks* g_hooks = nullptr;
}

void set_hooks(Hooks* h) noexcept {
    g_hooks = h;
}
Hooks* hooks() noexcept {
    return g_hooks;
}

namespace {
// The registered function whose range contains `address` and whose signature (if any) matches
// memory. Ranges can overlap (discovery keeps shared tails as their own functions), so the scan
// walks back from the first entry above the address.
const FunctionEntry* find_containing(std::uint32_t address, ::dream::Memory* m) noexcept {
    const auto& t = table();
    const std::uint32_t phys = address & 0x1FFFFFFFu;
    auto it =
        std::upper_bound(t.begin(), t.end(), phys,
                         [](std::uint32_t a, const FunctionEntry& e) { return a < e.address; });
    for (int n = 0; it != t.begin() && n < 1024; ++n) {
        --it;
        if (!it->end || phys < it->address || phys >= it->end)
            continue;
        if (!it->signature)
            return &*it;
        if (!m)
            continue;
        if (signature_matches(*it, *m, it->address))
            return &*it;
    }
    return nullptr;
}
}  // namespace

namespace {
bool trace_nonlocal() {
    static const bool on = std::getenv("DREAM_TRACE_NONLOCAL") != nullptr;
    return on;
}
}  // namespace

namespace {
thread_local unsigned indirect_depth = 0;
struct TailRunner {
    Ctx& context;
    ::dream::Memory& memory;
    const unsigned depth = indirect_depth;
    TailRunner* previous;
    bool pending = false;
    std::uint32_t pc = 0;
};
thread_local TailRunner* tail_runner = nullptr;
struct IndirectFrame {
    IndirectFrame() { ++indirect_depth; }
    ~IndirectFrame() { --indirect_depth; }
};
}  // namespace

// A plain-dispatch build deliberately leaves this symbol undefined. Linking an
// overlay translation that needs a tail runner must fail instead of misrouting a jump.
#ifndef DREAM_PLAIN_INDIRECT_DISPATCH
void tail_transfer(Ctx& c, ::dream::Memory& m, std::uint32_t pc) {
    if (tail_runner && &tail_runner->context == &c && &tail_runner->memory == &m &&
        indirect_depth == tail_runner->depth) {
        c.pc = pc;
        tail_runner->pc = pc;
        tail_runner->pending = true;
        return;
    }
    nonlocal_return(c, m, pc);
}
#endif

void nonlocal_return(Ctx& c, ::dream::Memory&, std::uint32_t pc) {
    if (trace_nonlocal())
        std::fprintf(stderr, "nonlocal: rts from pc 0x%08x to 0x%08x (r15 0x%08x)\n", c.pc, pc,
                     c.r[15]);
    c.pc = pc;
    throw NonLocalReturn{pc};
}

void resume_miss(Ctx& c, ::dream::Memory& m, std::uint32_t pc) {
    if (g_hooks) {
        g_hooks->on_resume(c, m, pc);
        return;
    }
    throw std::runtime_error("cannot resume translated code at " + hex(pc));
}

static void resume_unchecked(Ctx& c, ::dream::Memory& m, std::uint32_t pc) {
    if (trace_nonlocal()) {
        const FunctionEntry* e = find_containing(pc, &m);
        std::fprintf(stderr, "resume: 0x%08x -> %s 0x%08x (pr 0x%08x r15 0x%08x)\n", pc,
                     e ? (e->address == (pc & 0x1FFFFFFFu) ? "entry" : "inside") : "untranslated",
                     e ? e->address : 0u, c.pr, c.r[15]);
    }
    c.pc = pc;
#ifdef DREAM_GUEST_RETURNS
    auto& slot = g_resume_cache[(pc >> 1) & 255u];
    if (slot.fn && slot.phys == (pc & 0x1fffffffu)) {
        slot.fn(c, m, pc);
        return;
    }
#endif
    // A tail transfer can land on a native BIOS entry, whose table row has no
    // guest-code extent. Resolve exact entries before looking for containing code.
    if (GuestFn fn = find_function(pc, &m)) {
        fn(c, m);
        return;
    }
    const std::uint32_t phys = pc & 0x1FFFFFFFu;
    if (!interpreted(phys)) {
        if (const FunctionEntry* e = find_containing(pc, &m)) {
            if (e->address == phys) {
                e->fn(c, m);
                return;
            }
            if (e->resume) {
#ifdef DREAM_GUEST_RETURNS
                if (!has_overlays) slot = {phys, e->resume};
#endif
                e->resume(c, m, pc);
                return;
            }
        }
    }
    resume_miss(c, m, pc);
}

namespace {
void check_guest_return(Ctx& c, ::dream::Memory& m) {
#ifdef DREAM_GUEST_RETURNS
    if (m.guest_return_pending) {
        m.guest_return_pending = false;
        nonlocal_return(c, m, c.pc);
    }
#else
    (void)c;
    (void)m;
#endif
}
}
void resume_at(Ctx& c, ::dream::Memory& m, std::uint32_t pc) {
    resume_unchecked(c, m, pc);
    check_guest_return(c, m);
}

namespace {
template <typename Start>
void run_guest_impl(Ctx& c, ::dream::Memory& m, Start start) {
#ifdef DREAM_GUEST_RETURNS
    struct RestoreMode {
        ::dream::Memory& m;
        bool previous;
        ~RestoreMode() { m.allow_guest_return = previous; }
    } restore_mode{m, m.allow_guest_return};
    m.allow_guest_return = !has_overlays && !trace_nonlocal();
#ifdef DREAM_IOS_REGIONS
    // Only the USA translation propagates deferred returns at every call.
    if (pal_table) m.allow_guest_return = false;
#endif
#endif
    TailRunner runner{c, m, indirect_depth, tail_runner};
    tail_runner = &runner;
    struct RestoreRunner {
        TailRunner* previous;
        ~RestoreRunner() { tail_runner = previous; }
    } restore{runner.previous};
    const std::uint32_t stop_pr = c.pr;
    std::uint32_t pc = 0;
    bool resumed = false;
    for (;;) {
        try {
            if (!resumed) {
                start();
                if (!runner.pending
#ifdef DREAM_GUEST_RETURNS
                    && !m.guest_return_pending
#endif
                ) return;  // the entry function returned through PR
            } else {
                // After a non-local return, resume at its actual guest PC.
                resume_unchecked(c, m, pc);
            }
#ifdef DREAM_GUEST_RETURNS
            if (m.guest_return_pending) {
                m.guest_return_pending = false;
                pc = c.pc;
                if (pc == stop_pr) return;
                resumed = true;
                continue;
            }
#endif
            if (runner.pending) {
                pc = runner.pc;
                runner.pending = false;
                if (pc == stop_pr) return;
                resumed = true;
                continue;
            }
            if (c.pr == stop_pr)
                return;
            if (trace_nonlocal())
                std::fprintf(
                    stderr,
                    "run_guest: resumed code returned (pc 0x%08x), continuing at pr 0x%08x\n", c.pc,
                    c.pr);
            pc = c.pr;
        } catch (const NonLocalReturn& n) {
            if (n.pc == stop_pr)
                return;
            runner.pending = false;
            pc = n.pc;
            resumed = true;
        }
    }
}
}  // namespace

void run_guest(Ctx& c, ::dream::Memory& m, std::uint32_t entry) {
    run_guest_impl(c, m, [&] { resume_unchecked(c, m, entry); });
}

void run_guest(Ctx& c, ::dream::Memory& m, GuestFn entry) {
    run_guest_impl(c, m, [&] { entry(c, m); });
}

namespace {
void dispatch_indirect(Ctx& c, ::dream::Memory& m, std::uint32_t target) {
    if (GuestFn fn = find_function(target, &m)) {
        fn(c, m);
        return;
    }
    // A call or jump through a register that lands *inside* an already-translated function. That
    // is an ordinary thing for SH-4 code to do and it is not a missing translation: the block is
    // compiled, it simply is not a function entry and so has no row of its own in the table. The
    // function's resume entry can start at any of its block starts, which is the same door a
    // non-local return comes through.
    //
    // Without this, the only way to reach such a block was to name it in the game's TOML as an
    // extra discovery seed -- which gives it top rank, makes the enclosing function's branch to it
    // "foreign" (translator/src/analysis/discover.cpp), and truncates that function. Crazy Taxi's
    // display-list builder was split that way and produced corrupt texture control words: 152
    // texture decode failures against none. Reaching the block is the runtime's job, not the
    // config's.
    const std::uint32_t phys = target & 0x1FFFFFFFu;
    if (!interpreted(phys)) {
        if (const FunctionEntry* e = find_containing(target, &m); e && e->resume) {
            c.pc = target;
            // resume() dispatches on its own block starts and calls resume_miss for anything else,
            // so a target that is inside the range but not a block start still faults honestly
            // rather than running from the wrong place.
            e->resume(c, m, target);
            return;
        }
    }
    if (g_hooks) {
        g_hooks->on_untranslated(c, m, target);
        return;
    }
    throw std::runtime_error("untranslated call target " + hex(target) + " from pc " + hex(c.pc));
}

}  // namespace

#ifdef DREAM_GUEST_RETURNS
// Translated callers propagate the pending return. A native caller must
// unwind its own frames, including interrupt bookkeeping and destructors.
void call_guest_indirect(Ctx& c, ::dream::Memory& m, std::uint32_t target) {
    dispatch_indirect(c, m, target);
}
#endif

void call_indirect(Ctx& c, ::dream::Memory& m, std::uint32_t target) {
#ifdef DREAM_PLAIN_INDIRECT_DISPATCH
    dispatch_indirect(c, m, target);
    check_guest_return(c, m);
#else
    IndirectFrame frame;
    // Routine overlay tail jumps need not unwind every caller.
    // Each indirect call has a runner at its own depth. True non-local returns still
    // throw through this scope to run_guest; never catch them at a guest call boundary.
#ifdef DREAM_IOS_REGIONS
    const bool local_tails = pal_table;
#else
    static const bool local_tails = [] {
        const char* e = std::getenv("DREAM_LOCAL_TAILS");
#ifdef _WIN32
        constexpr bool default_enabled = true;
#else
        constexpr bool default_enabled = false;
#endif
        // Keep the original path available for diagnosis; Linux stays opt-in.
        const bool enabled = e && *e ? *e == '1' : default_enabled;
        if (enabled) std::printf("dispatch: local tail runners enabled\n");
        return enabled;
    }();
#endif
    // Interrupt delivery owns an extra host frame and its RTE bookkeeping.
    // Preserve its original unwind path while evaluating ordinary-call tails.
    if (!local_tails || (g_hooks && g_hooks->in_exception_frame())) {
        dispatch_indirect(c, m, target);
        check_guest_return(c, m);
        return;
    }
    TailRunner runner{c, m, indirect_depth, tail_runner};
    tail_runner = &runner;
    struct RestoreRunner {
        TailRunner* previous;
        ~RestoreRunner() { tail_runner = previous; }
    } restore{runner.previous};
    const std::uint32_t return_pc = c.pr;
    dispatch_indirect(c, m, target);
    while (runner.pending) {
        const auto pc = runner.pc;
        runner.pending = false;
        if (pc == return_pc) return;
        resume_at(c, m, pc);
        // Resume entries deliberately leave their final PR to the runner. A
        // different PR abandons this call, rather than returning to its C++ caller.
        if (!runner.pending && c.pr != return_pc)
            nonlocal_return(c, m, c.pr);
    }
#endif
}

#ifdef DREAM_GUEST_RETURNS
bool deliver_guest_irq(Ctx& c, ::dream::Memory& m) {
    if (g_hooks) g_hooks->on_guest_poll(c, m);
    else c.next_event = ~std::uint64_t{0};
    return m.guest_return_pending;
}
#endif

void deliver_irq(Ctx& c, ::dream::Memory& m) {
    if (g_hooks) {
        g_hooks->on_poll(c, m);
        return;
    }
    c.next_event = ~std::uint64_t{0};  // the bare harness never raises interrupts
}

void trapa(Ctx& c, ::dream::Memory& m, std::uint32_t imm) {
    if (g_hooks) {
        g_hooks->on_trapa(c, m, imm);
        return;
    }
    throw std::runtime_error("TRAPA #" + std::to_string(imm) + " at " + hex(c.pc) +
                             " (no exception model in the bare harness)");
}

bool rte(Ctx& c, ::dream::Memory& m) {
    if (g_hooks) {
        const bool unwind = g_hooks->in_exception_frame();
        g_hooks->on_rte(c, m);
        return unwind;
    }
    // The bare harness delivers no exceptions, so an RTE can only be a jump.
    write_sr(c, c.ssr);
    c.pc = c.spc;
    return false;
}

void unimplemented(Ctx& c, std::uint32_t raw, std::uint32_t pc) {
    char buf[96];
    std::snprintf(buf, sizeof buf, "unimplemented instruction 0x%04x at 0x%08x", raw, pc);
    c.pc = pc;
    throw std::runtime_error(buf);
}

// DREAM_TRACE_RETURNS=path: one line per guest return with the rts address and the register
// state, from translated code built with --trace and from the dev interpreter alike, so the two
// runs of a title can be diffed to the first divergent return (docs/runtime-devinterp.md).
void trace_return(Ctx& c, ::dream::Memory&, std::uint32_t rts_pc) {
    static FILE* out = [] {
        const char* path = std::getenv("DREAM_TRACE_RETURNS");
        return path ? std::fopen(path, "w") : nullptr;
    }();
    if (!out)
        return;
    std::fprintf(out, "%08x", rts_pc);
    for (int i = 0; i < 16; ++i) std::fprintf(out, " %08x", c.r[i]);
    std::fprintf(out, " %08x %08x\n", c.pr, read_sr(c));
}

}  // namespace dream::sh4
