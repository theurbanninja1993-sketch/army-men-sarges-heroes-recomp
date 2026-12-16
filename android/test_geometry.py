"""Compare the shortcut to the user's locally generated guest instructions."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from geometry import pair_runs, ram_blocks, fold_stack, TRANSFERS, transfers, calculations, divisions, loops, packets, normal_block, submission_blocks

here = Path(__file__).resolve().parent
runtime = here.parent / "dreamcomp/engine/runtime/include"

# Use the real inline memory accessors, with separate store queues for each
# side. Random float bit patterns exercise NaNs and signed zero without math.
driver = r"""
#include "usa_geometry.h"
#ifndef ARMY_SUBMISSION_STANDALONE
#include "dream/runtime/system.h"
#include "dream/runtime/pvr/core.h"
#endif
#include "dream/runtime/sh4/ops.h"
#include <array>
#include <cassert>
#include <random>
#include <cstdio>

using namespace dream::sh4;
using namespace army;
using U = std::uint32_t;
using H = std::uint16_t;
using Queue = std::array<U,16>;

void original(Corner k, Ctx& c, dream::Memory& m) {
    switch (k) {
        // REFERENCE
    }
}

template<Corner k>
void test(dream::BareMemory& m, std::mt19937& rng) {
    constexpr U aliases[] = {0x8c000000,0x0d000000,0xae000000,0xcf000000};
    for (unsigned n = 0; n < 4096; n++) {
        Ctx c{};
        for (auto& x : c.r) x = rng();
        const U start = aliases[n % 4];
        const U table = k == First || k == Last ? 0x8c146230u : start + 0x600;
        // All 65536 face records must stay clear of the global table at 0x146230.
        const U list = start + 0x1000, faces = start + 0x800000, points = start + 0x300000;
        const U texture = start + 0x500000, colors = start + 0x600000, extra = start + 0x700000;
        c.r[3] = 10; c.r[4] = list; c.r[5] = 8; c.r[8] = start + 0x100;
        c.r[9] = table; c.r[10] = faces; c.r[11] = points;
        c.r[12] = 0xe0000000u | (rng() & 0x007fffe0u);
        c.r[13] = k == Last ? 5 : 4; c.r[14] = start + 0x200;
        m.write32(c.r[14]+4, list);
        m.write32(c.r[8]+36, faces);
        m.write32(table+12, points); m.write32(table+20, texture);
        m.write32(table+24, colors); m.write32(table+28, extra);
        const H index = rng(), i = rng(), uv = rng(), col = rng();
        m.write16(list+8, index);
        const U f = faces + 26*index + (k == First ? 2 : k == Second ? 10 : 18);
        m.write16(f,i); m.write16(f+4,uv); m.write16(f+6,col);
        for (U j=16; j<=24; j+=4) m.write32(points+28*i+j,rng());
        m.write32(texture+8*uv,rng()); m.write32(texture+8*uv+4,rng());
        m.write32(colors+4*col,rng()); m.write32(extra+4*i,rng());

        Queue q{};
        for (auto& x : q) x = rng();
        Queue expected = q;
        Ctx ref = c;
        m.fast_sq = expected.data();
        original(k,ref,m);
        m.fast_sq = q.data();
        auto reject = [&](Ctx in) {
            const Ctx before = in;
            const auto queue = q;
            assert(!vertex<k>(in,m));
            assert(q == queue && !std::memcmp(&before,&in,sizeof(in)));
        };
        Ctx bad = c;
        bad.r[12] += 4;
        reject(bad);
        bad.r[12] = start;
        reject(bad);
        m.fast_sq = nullptr;
        reject(c);
        m.fast_sq = q.data();
        m.write32(table+20, 0x8cfffffcu - 8*uv);
        reject(c);
        m.write32(table+20, 0x10000000u);
        reject(c);
        m.write32(table+20, texture);
        assert(vertex<k>(c,m));
        for (unsigned j = 0; j < 16; ++j)
            if (c.r[j] != ref.r[j])
                std::fprintf(stderr, "register %u expected %x got %x\n",j,ref.r[j],c.r[j]);
        assert(!std::memcmp(&c,&ref,sizeof(c)) && q == expected);
        m.fast_sq = nullptr;
    }
}

void color_iteration(ColorMode mode, Ctx& c, dream::Memory& m) {
    switch (mode) {
        // COLOR_REFERENCE
    }
}

template<ColorMode mode>
void test_colors(dream::BareMemory& m, std::mt19937& rng) {
    constexpr U dst = 0x8c001000, src = 0xac002000, limit = 0xcc003000;
    for (U trial = 0; trial < 2048; ++trial) {
        Ctx c{};
        for (auto& x : c.r) x = rng();
        for (auto& v : c.fr) v = static_cast<int>(rng()) / 1073741824.f;
        const U count = 2 + rng() % 64;
        c.cycles = 10;
        c.next_event = 10 + rng() % 3500;
        c.t = 1;
        m.write16(limit, count);
        if constexpr (mode == Tint) {
            if (trial % 8 == 0)
                for (unsigned i=0; i<4; ++i) c.fr[i] = u2f(rng());
            c.r[1] = src; c.r[3] = 0; c.r[4] = limit; c.r[5] = dst;
        } else if constexpr (mode == Solid) {
            c.r[7] = dst; c.r[14] = 0; c.r[4] = limit;
        } else {
            c.r[3] = limit; c.r[7] = 0x8c004000; c.r[0] = 0; c.r[8] = 0;
            m.write32(c.r[7]+28,dst);
        }
        for (U i=0; i<count; ++i) m.write32(src+4*i,rng());
        auto* bytes = m.ram() + 0x1000;
        std::memset(bytes, 0x55, 260);
        // A deadline exactly on the back edge belongs to the guest. Also
        // reject writes that could change subsequent reads through a mirror.
        auto reject = [&](Ctx blocked) {
            const Ctx initial = blocked;
            colors<mode>(blocked,m);
            assert(!std::memcmp(&initial,&blocked,sizeof(initial)));
            assert(m.read16(limit) == count);
            for (unsigned j=0; j<260; ++j) assert(bytes[j] == 0x55);
        };
        Ctx blocked = c;
        blocked.next_event = c.cycles + (mode == Tint ? 45 : mode == Solid ? 14 : 12);
        reject(blocked);
        blocked.next_event = 100000;
        m.fast_stores = false;
        reject(blocked);
        m.fast_stores = true;
        if constexpr (mode == Tint) blocked.r[5] = 0x8c003000;
        if constexpr (mode == Solid) blocked.r[7] = 0x8c003000;
        if constexpr (mode == Clear) m.write32(c.r[7]+28,0x8c003000);
        reject(blocked);
        if constexpr (mode == Clear) m.write32(c.r[7]+28,dst);
        Ctx ref = c;
        colors<mode>(c,m);
        const U cost = mode == Tint ? 45 : mode == Solid ? 14 : 12;
        const U passes = ref.next_event <= ref.cycles ? 0 :
            static_cast<U>((ref.next_event - ref.cycles - 1) / cost);
        assert(c.cycles == ref.cycles + std::min(count - 1, passes) * cost);
        assert(c.cycles == 10 || c.cycles < c.next_event);
        std::array<std::uint8_t,260> result;
        std::memcpy(result.data(),bytes,260);
        std::memset(bytes, 0x55, 260);
        while (ref.cycles < c.cycles) {
            color_iteration(mode,ref,m);
            assert(ref.t);
        }
        assert(!std::memcmp(&c,&ref,sizeof(c)));
        assert(!std::memcmp(result.data(),bytes,260));
    }
}

void reference_normal(Ctx& c, dream::Memory& m) {
    // NORMAL_REFERENCE
}

void test_normals(dream::BareMemory& m, std::mt19937& rng) {
    constexpr U stack = 0x8c001000, positions = 0x0d004000, normals = 0xac006000;
    constexpr U table = 0x8c146230;
    m.write32(table + 12, positions);
    m.write32(table + 16, normals);
    m.write32(stack, 0x8c002000);
    m.write32(stack + 20, 0x8c002100);
    m.write32(0x8c002104, 0x8c002200);
    m.write32(0x8c002024, 0x8c002400);
    for (U trial=0; trial < 4096; ++trial) {
        Ctx c{};
        for (auto& x : c.r) x = rng();
        c.r[15] = stack; c.r[14] = 2 * (rng() % 20);
        c.r[4] = rng() % 8; c.r[11] = rng() % 8;
        const U face = rng() % 32;
        m.write16(0x8c002200 + c.r[14],face);
        m.write16(0x8c002400 + 26*face + 18,rng() % 8);
        m.write32(stack + 28,rng());
        for (U i=0; i<56; ++i) {
            const auto v = static_cast<float>(static_cast<int>(rng())) / 1234567.0f;
            m.write32(positions + 4*i, f2u(v));
        }
        std::array<U,24> initial{}, expected{};
        for (auto& x : initial) x = f2u(static_cast<float>(static_cast<int>(rng())) / 12345.f);
        auto* data = m.ram() + (normals & 0xffffff);
        std::memcpy(data, initial.data(), sizeof(initial));
        auto* spills = m.ram() + (stack & 0xffffff) + 28;
        U before[3], after[3];
        std::memcpy(before,spills,12);
        Ctx ref = c;
        reference_normal(ref,m);
        std::memcpy(after,spills,12);
        std::memcpy(expected.data(),data,sizeof(expected));
        std::memcpy(spills,before,12);
        std::memcpy(data,initial.data(),sizeof(initial));
        for (const U bad : {0xac00101cu, 0x8c146240u, 0x10000000u}) {
            Ctx blocked = c;
            m.write32(table+16,bad - 12*c.r[4]);
            assert(!accumulate_normal(blocked,m));
            assert(!std::memcmp(&blocked,&c,sizeof(c)));
            assert(!std::memcmp(spills,before,12));
            assert(!std::memcmp(data,initial.data(),sizeof(initial)));
        }
        m.write32(table+16,normals);
        assert(accumulate_normal(c,m));
        assert(!std::memcmp(&c,&ref,sizeof(c)));
        assert(!std::memcmp(spills,after,12));
        assert(!std::memcmp(data,expected.data(),sizeof(expected)));
    }
}

static void fn_0c01c924(Ctx& c, dream::Memory& m) {
    constexpr U resume_pc = 0;
    const U entry_pr = c.pr;
    // TRANSFORM
}
static void reference_project(Ctx& c, dream::Memory& m) {
    // PROJECT
L_0c02086c: return;
}
static int reference_visibility(Ctx& c, dream::Memory& m) {
    // VISIBILITY
L_0c02099c: return 1;
L_0c020cc2: return 2;
}
static void reference_submit(Ctx& c, dream::Memory& m) {
    // SUBMIT
}

#ifndef ARMY_SUBMISSION_STANDALONE
static void reference_fifo(Ctx& c, dream::Memory& m) {
    // FIFO_REFERENCE
}

static void reference_material(Ctx& c, dream::Memory& m) {
    // MATERIAL_REFERENCE
L_0c020926: return;
}

static void reference_group(Ctx& c, dream::Memory& m, U last) {
L_0c0208fc:
    // GROUP_REFERENCE
L_0c020d8a: assert(false);
}

struct FifoRig {
    dream::System sys;
    dream::pvr::Core core{sys.sched,sys.holly,sys.spg,sys.memory};
    dream::sched::Scheduler initial = sys.sched;

    FifoRig() {
        sys.memory.map_mmio(core.kFifoBase,core.kFifoEnd,&core);
        sys.memory.set_qacr(0,0x10);
        sys.memory.set_qacr(1,0x10);
        sys.install();
    }

    void start(const Ctx& before) {
        sys.ctx=before;
        sys.sched=initial;
        core.reset();
        const U header[8]={0x80000008};
        core.write_burst(core.kFifoBase,header);
        std::memset(sys.memory.fast_sq,0,64);
    }

    void compare(const Ctx& before, dream::BareMemory& m, bool high) {
        // Copy only the synthetic inputs used by the strip test.
        for (U addr=0x20000; addr<=0x90000; addr+=0x10000)
            std::memcpy(sys.memory.fast_ram+addr,m.ram()+addr,1024*4);
        std::memcpy(sys.memory.fast_ram+0x146230,m.ram()+0x146230,32);
        if (high) {
            std::memcpy(sys.memory.fast_ram+0xfff000,m.ram()+0x20000,4096);
            sys.memory.write32(0x8c14623c,0x8cfff000);
        }
        start(before);
        reference_fifo(sys.ctx,sys.memory);
        const auto after=sys.ctx;
        const auto stream=core.ta.stream;
        const auto deadline=sys.sched.now();
        const auto cursor=core.reg(core.kTaItpCurrent);
        Queue sq;
        std::memcpy(sq.data(),sys.memory.fast_sq,64);
        start(before);
        assert(submit_strip(sys.ctx,sys.memory));
        assert(std::memcmp(&after,&sys.ctx,sizeof(after))==0);
        assert(stream==core.ta.stream);
        assert(deadline==sys.sched.now());
        assert(cursor==core.reg(core.kTaItpCurrent));
        assert(std::memcmp(sq.data(),sys.memory.fast_sq,64)==0);
        sys.memory.write32(0x8c14623c,m.read32(0x8c14623c));
    }

    void group(Ctx before, U count, bool high) {
        auto& m=sys.memory;
        constexpr U materials=0x8c001000;
        const U sp=high ? 0x8dfffc00 : 0x8c000500;
        // The projected buffer is shorter than the theoretical 65,536
        // records. Access the stack through another alias of the same RAM.
        constexpr U global_points=0x8c14623c, high_points=0x8cfff000;
        const U saved=m.read32(global_points);
        if (high) {
            std::memcpy(m.fast_ram+0xfff000,m.fast_ram+(saved&0xffffff),4096);
            m.write32(global_points,high_points);
        }
        const U strips=std::min(64u/(count+2),6u);
        before.r[15]=sp;
        // The entry point initializes its own inner-loop index. The outer
        // index may already be nonzero when another material ended a group.
        const U first=count%7;
        m.write16(before.r[8]+12, first+strips);
        m.write32(before.r[8]+32,materials);
        for (U k=0;k<256;++k) m.write32(materials+4*k,0x123456);
        m.write32(sp+12,0);
        m.write32(sp+16,0x123456);
        const U strip=before.r[14];
        for (U j=1;j<strips;++j) {
            const U offset=j%count;
            m.write16(strip+j*8,count-offset);
            m.write32(strip+j*8+4,m.read32(strip+4)+2*offset);
        }
        start(before);
        m.write32(sp+8,first);
        // A material change must stop at the same register state before
        // the translated strip loop and header packet copy take over.
        m.write32(sp+16,0x654321);
        auto expected=before;
        reference_material(expected,m);
        const U pending=m.read32(sp+12), selected=m.read32(sp+16);
        m.write32(sp+12,0);
        m.write32(sp+16,0x654321);
        assert(submit_group(sys.ctx,m)==2);
        assert(!std::memcmp(&expected,&sys.ctx,sizeof(expected)));
        assert(m.read32(sp+12)==pending && m.read32(sp+16)==selected);
        start(before);
        m.write32(sp+12,0);
        reference_group(sys.ctx,m,strip+8*(strips-1));
        const auto after=sys.ctx;
        const auto stream=core.ta.stream;
        const auto deadline=sys.sched.now();
        Queue sq;
        std::memcpy(sq.data(),m.fast_sq,64);
        start(before);
        m.write32(sp+8,first);
        sys.ctx.next_event=before.cycles+20;
        assert(!submit_group(sys.ctx,m));
        // The first strip’s final PREF deadline, even when the last corner is visible.
        sys.ctx.next_event=before.cycles+222+98*count+4-71;
        assert(!submit_group(sys.ctx,m));
        assert(m.read32(sp+8)==first);
        sys.ctx=before;
        if (high) {
            const auto index=m.read32(strip+4);
            const auto face=m.read32(before.r[8]+36);
            const auto field=face+26*m.read16(index+2*count)+18;
            const auto vertex=m.read16(field);
            const auto untouched=core.ta.stream;
            // Reject a flag on the pending index store or outside RAM,
            // but accept a flag across a valid mirror boundary.
            for (H invalid : {H(110),H(200)}) {
                m.write32(global_points,invalid==200 ? 0x8ffff000 : high_points);
                m.write16(field,invalid);
                assert(!submit_group(sys.ctx,m));
                assert(core.ta.stream==untouched && m.read32(sp+8)==first);
                assert(!std::memcmp(&sys.ctx,&before,sizeof(before)));
            }
            m.write32(global_points,high_points);
            m.write16(field,200);
            for (U flag : {0u,1u}) {
                m.write16(high_points+28*200,flag);
                start(before);
                m.write32(sp+8,first);
                reference_group(sys.ctx,m,strip+8*(strips-1));
                const auto mirror=sys.ctx;
                const auto mirror_stream=core.ta.stream;
                const auto mirror_time=sys.sched.now();
                start(before);
                m.write32(sp+8,first);
                assert(submit_group(sys.ctx,m)==1);
                assert(!std::memcmp(&mirror,&sys.ctx,sizeof(mirror)));
                assert(mirror_stream==core.ta.stream && mirror_time==sys.sched.now());
            }
            m.write16(field,vertex);
            start(before);
            m.write32(sp+8,first);
        }
        assert(submit_group(sys.ctx,m)==1);
        assert(stream==core.ta.stream && deadline==sys.sched.now());
        assert(m.read32(sp+8)==first+strips-1);
        assert(!std::memcmp(&after,&sys.ctx,sizeof(after)));
        assert(!std::memcmp(sq.data(),m.fast_sq,64));
        if (high && strips>1) {
            // Only the second strip has an invalid lookahead. The first
            // must still commit with its own terminal register offsets.
            constexpr U next_list=0x8c005000;
            m.write32(strip+12,next_list);
            m.write16(strip+8,1);
            m.write16(next_list,0);
            m.write16(next_list+2,100);
            m.write16(m.read32(before.r[8]+36)+26*100+18,110);
            start(before);
            m.write32(sp+8,first);
            reference_group(sys.ctx,m,strip);
            const auto single=sys.ctx;
            const auto prefix=core.ta.stream;
            const auto last=sys.sched.now();
            start(before);
            assert(submit_group(sys.ctx,m));
            assert(!std::memcmp(&single,&sys.ctx,sizeof(single)));
            assert(prefix==core.ta.stream && sys.sched.now()==last);
            assert(m.read32(sp+8)==first);
        }
        m.write32(global_points,saved);
    }
};
#endif

void test_submission(dream::BareMemory& m, std::mt19937& rng) {
#ifndef ARMY_SUBMISSION_STANDALONE
    FifoRig fifo;
#endif
    constexpr U src = 0xac010000, points = 0x8c020000, globals = 0x8c146230;
    constexpr U model = 0x8c030000, strip = 0x0d040000, list = 0x8c050000, faces = 0x8c060000;
    m.write32(globals + 12,points);
    m.write32(globals + 20,0x8c070000);
    m.write32(globals + 24,0x8c080000);
    m.write32(globals + 28,0x8c090000);
    m.write32(strip+4,list);
    m.write32(model+36,faces);
    for (U n=0; n<4097; ++n) {
        Ctx c{};
        for (auto& x : c.r) x = rng();
        auto random_float = [&] {return static_cast<float>(static_cast<int>(rng())) / 1.0e8f;};
        for (auto& v : c.xf) v = random_float();
        for (auto a : {0x8c145840u,0x8c1458f4u,0x8c1458c8u,0x8c145810u,
                       0x8c145808u,0x8c1458dcu,0x0c0208d8u})
            m.write32(a,f2u(random_float()));
        for (U j=4; j<=12; j+=4) m.write32(src+j,f2u(random_float()));
        c.r[9] = src; c.r[10] = points;
        c.next_event = 6;
        auto ref = c;
        assert(!project(c,m) && !std::memcmp(&ref,&c,sizeof(c)));
        c.next_event = UINT64_MAX; ref = c;
        auto* output = m.ram() + (points & 0xffffff);
        std::memset(output,0x55,28);
        reference_project(ref,m);
        std::uint8_t projected[28];
        std::memcpy(projected,output,28);
        std::memset(output,0x55,28);
        assert(project(c,m));
        assert(!std::memcmp(&ref,&c,sizeof(c)) && !std::memcmp(projected,output,28));

        // Compare batches with repeated original transforms and the taken
        // loop edge. Stop immediately before the last translated loop test.
        auto batch = c;
        batch.r[8]=model;
        batch.r[9]=src;
        batch.r[10]=points;
        batch.r[11]=0;
        batch.cycles=0;
        batch.next_event = n%4 == 0 ? UINT64_MAX : 7 + rng()%1000;
        const U vertices = 1 + n%31;
        m.write16(model+42,vertices);
        for (U j=1; j<vertices; ++j)
            for (U k=4; k<=12; k+=4) m.write32(src+16*j+k,f2u(random_float()));
        std::array<std::uint8_t, 32*28> projected_batch;
        std::memset(output,0x55,projected_batch.size());
        auto scalar=batch;
        for (;;) {
            reference_project(scalar,m);
            if (scalar.r[11]+1 >= vertices || scalar.cycles+16 >= scalar.next_event) break;
            scalar.cycles += 10;
            ++scalar.r[11];
            scalar.r[9] += 16;
            scalar.r[10] += 28;
        }
        std::memcpy(projected_batch.data(),output,projected_batch.size());
        std::memset(output,0x55,projected_batch.size());
        assert(project_run(batch,m));
        assert(!std::memcmp(&scalar,&batch,sizeof(batch)));
        assert(!std::memcmp(projected_batch.data(),output,projected_batch.size()));

        // Exercise exactly 34 packets and the first strip too long to stage.
        const U count = n < 2 ? 32 + n : 1 + n % 32;
        m.write16(strip, count);
        c.r[8]=model; c.r[14]=strip; c.r[13]=n < 2 ? 0 : rng()%count;
        c.r[12] = 0xe0100000 + ((n & 1) * 32);
        for (U i=0; i<=count; ++i) {
            m.write16(list+2*i, i);
            for (U j=0; j<3; ++j) {
                const U v = i*3+j;
                const U record = faces + 26*i + 2 + 8*j;
                m.write16(record,v); m.write16(record+4,v); m.write16(record+6,v);
                m.write16(points+28*v, (n > 1 && n%2 && rng()%5==0) ? 0x4000 : 1);
                for (U k=16; k<=24; k+=4) m.write32(points+28*v+k,rng());
                m.write32(0x8c070000+8*v,rng()); m.write32(0x8c070004+8*v,rng());
                m.write32(0x8c080000+4*v,rng()); m.write32(0x8c090000+4*v,rng());
            }
        }
        ref=c;
        const auto branch=reference_visibility(ref,m);
        assert(visibility(c,m)==branch && !std::memcmp(&ref,&c,sizeof(c)));

        auto* dest=m.ram()+(c.r[12]&0xffffff);
        std::array<std::uint8_t,1120> expected{};
        std::memset(dest,0x5a,expected.size());
        Queue actual{}, reference{};
        m.fast_sq=actual.data(); m.queues_to_ram=false;
        auto reject = [&](Ctx in) {
            const Ctx before = in;
            assert(!submit_strip(in,m));
            assert(!std::memcmp(&before,&in,sizeof(in)) && actual==reference);
            for (U k=0; k<expected.size(); ++k) assert(dest[k]==0x5a);
        };
        reject(c);
        m.queues_to_ram=true;
        if (count > 32) {
            reject(c);
            m.fast_sq=nullptr;
            continue;
        }
#ifndef ARMY_SUBMISSION_STANDALONE
        fifo.compare(c,m,(n & 4) != 0);
        if (!(n%2)) fifo.group(c,count,(n & 2) != 0);
#endif
        auto alias=c;
        alias.r[12]=0xe0040000; // output aliases the strip through a RAM mirror
        reject(alias);
        alias.r[12]=0xe0ffffe0; // output would cross the end of RAM
        reject(alias);
        const auto texture=m.read32(globals+20);
        m.write32(globals+20,0x10000000u);
        reject(c);
        m.write32(globals+20,texture);
        if (n%2==0 && c.r[13]+1 < count) {
            auto limited=c;
            limited.next_event=c.cycles+236;
            reject(limited);
        }
        m.fast_sq=reference.data();
        reference_submit(ref,m);
        std::memcpy(expected.data(),dest,expected.size());
        std::memset(dest,0x5a,expected.size());
        m.fast_sq=actual.data();
        assert(submit_strip(c,m));
        assert(!std::memcmp(dest,expected.data(),expected.size()) && actual==reference);
        assert(!std::memcmp(&ref,&c,sizeof(c)));
        m.fast_sq=nullptr;
    }
    m.queues_to_ram=false;
}

// LIBRARY_STEPS

static void ref_div(Ctx& c) {
    // DIVISION
}
static void ref_affine(Ctx& c, dream::Memory& m) {
    // AFFINE
}
static void ref_matrix(Ctx& c, dream::Memory& m) {
    // MATRIX
}
static int ref_normalize(Ctx& c, dream::Memory& m) {
    // NORMALIZE
L_0c0205ae: return 3;
L_0c0205ba: return 2;
L_0c0205c8: return 1;
}

void ref_spin(Ctx& c) {
L_0c03567a:
    // SPIN
}

void test_calculations(dream::BareMemory& m, std::mt19937& rng) {
    for (auto [reg, reference] : {LIBRARY_CASES}) {
        for (unsigned i = 0; i < 32768; ++i) {
            Ctx c{};
            for (auto& x : c.r) x = rng();
            c.sr = rng() & ~(SR_Q | SR_M);
            c.r[reg] = 0;
            c.r[0] = i%3 ? 1 + rng()%65535 : (rng()>>1)|1;
            c.r[1] = i%4 ? rng()>>1 : i%8 ? 0 : 0x7fffffffu;
            auto ref = c;
            reference(ref);
            assert(divide_steps(c, reg) && !std::memcmp(&ref, &c, sizeof(c)));
        }
        for (unsigned i = 0; i < 7; ++i) {
            Ctx c{};
            c.r[0] = 7;
            if (i == 0) c.sr = SR_Q;
            if (i == 1) c.sr = SR_M;
            if (i == 2) c.t = 1;
            if (i == 3) c.r[reg] = 1;
            if (i == 4) c.r[0] = 0;
            if (i == 5) c.r[0] = ~0u;
            if (i == 6) c.r[1] = ~0u;
            auto ref = c;
            assert(!divide_steps(c, reg) && !std::memcmp(&ref, &c, sizeof(c)));
        }
    }
    std::puts("98,304 library division comparisons passed");
    for (unsigned i=0;i<4096;++i) {
        Ctx c{};
        c.r[0]=i%3 ? rng()%1024 : ~0u - rng()%16;
        c.r[1]=rng()%4096;
        c.cycles=32;
        c.next_event=rng()%2048;
        auto ref=c;
        ref_spin(ref);
        movie_spin(c);
        ref_spin(c);
        assert(!std::memcmp(&ref,&c,sizeof(c)));
    }
    constexpr U base=0x8c060000, sp=base+192;
    auto* data=m.ram()+0x60000;
    for (unsigned i=0;i<4096;++i) {
        Ctx c{};
        for (auto& x:c.r) x=rng();
        c.sr=rng();
        c.r[1]=rng()>>1;
        c.r[2]=(i%2) ? 2 : (rng()>>1)|1;
        auto ref=c;
        ref_div(ref);
        assert(positive_division(c) && !std::memcmp(&ref,&c,sizeof(c)));
        c.r[1]=~0u;
        assert(!positive_division(c));
        c.r[1]=0;
        c.r[2]=0;
        assert(!positive_division(c));
        auto rnd=[&] {
            if (i % 4 == 0) {
                // Include subnormals, signed zeros and finite values large
                // enough to overflow intermediate products.
                const U bits=rng();
                return u2f((bits & 0x7f800000u)==0x7f800000u ? bits & 0x80000000u : bits);
            }
            return static_cast<float>(static_cast<int>(rng())) / 1.0e7f;
        };
        for (auto& f:c.fr) f=rnd();
        for (U k=0;k<320;k+=4) m.write32(base+k,f2u(rnd()));
        c.r[15]=sp; c.r[4]=base; c.r[5]=base+64; c.r[6]=base+128;
        c.fr[3]=0; c.r[12]=0;
        for (bool affine:{false,true}) {
            c.r[0]=affine ? 3 : 4;
            const U index=i%c.r[0];
            m.write32(sp,affine ? index*4 : index*16);
            m.write32(sp+4,index*16);
            m.write32(sp+8,0); m.write32(sp+12,sp+24);
            m.write32(sp+16,c.r[6]+12); m.write32(sp+20,c.r[6]+48);
            m.write32(sp+24,c.r[5]+48); m.write32(sp+28,0); m.write32(sp+36,c.r[4]+48);
            const auto fn=affine ? affine_row : matrix_row;
            c.next_event=c.cycles+(affine?280:321);
            ref=c;
            assert(!fn(c,m) && !std::memcmp(&ref,&c,sizeof(c)));
            ++c.next_event;
            auto alias=c;
            if (affine) alias.r[6]=alias.r[4]^0x20000000u;
            else alias.r[5]=sp^0x20000000u;
            const auto saved=alias;
            assert(!fn(alias,m) && !std::memcmp(&alias,&saved,sizeof(alias)));
            m.fast_stores=false;
            assert(!fn(c,m));
            m.fast_stores=true;
            std::array<unsigned char,320> before, expected;
            std::memcpy(before.data(),data,320);
            ref=c;
            (affine?ref_affine:ref_matrix)(ref,m);
            std::memcpy(expected.data(),data,320);
            std::memcpy(data,before.data(),320);
            assert(fn(c,m));
            assert(!std::memcmp(expected.data(),data,320));
            assert(!std::memcmp(&ref,&c,sizeof(c)));
        }
        c.r[9]=0;
        m.write32(sp+12,base);
        m.write32(0x0c020618,f2u(i%3 ? 0.000001f : 1.e6f));
        m.write8(0x8c146048,i%2);
        std::array<unsigned char,12> before,expected;
        std::memcpy(before.data(),data,12);
        ref=c;
        const int branch=ref_normalize(ref,m);
        std::memcpy(expected.data(),data,12);
        std::memcpy(data,before.data(),12);
        assert(normalize(c,m)==branch);
        assert(!std::memcmp(expected.data(),data,12) && !std::memcmp(&ref,&c,sizeof(c)));
    }
    std::puts("4,096 division, matrix, affine and normalization comparisons passed");
}

void transfer(U which, Ctx& c, dream::Memory& m, bool fast) {
    switch (which) {
        // TRANSFER_REFERENCE
    }
}

void test_transfers(dream::BareMemory& m) {
    std::mt19937 rng(0x67b1);
    const U width[] = {4,2,1,4,2,1,1,8,4};
    const U src[] = {5,5,0,7,5,7,5,5,5};
    const U dst[] = {7,7,7,5,7,5,0,4,4};
    std::array<U,384> data, result;
    for (U i=0; i<9; ++i) for (U k=0; k<1024; ++k) {
        Ctx c{};
        for (auto& x : c.r) x=rng();
        const U n=1+rng()%64, w=width[i];
        const U end=i>=3 && i<6 ? n*w : 0;
        c.r[6]=n;
        c.r[src[i]]=0x8c000100+end;
        // Both directions of physical overlap through different RAM aliases.
        c.r[dst[i]]=0xac000100+end+(k%3==0 ? w : k%3==1 ? -w : 640);
        if (i==6) { c.r[7]=rng()%n; c.r[5]=rng(); }
        if (i>=7 && k%4==0) c.r[4]=0xe0000000+(rng()%8)*8;
        c.cycles=1234;
        c.next_event=c.cycles+(k%5 ? rng()%(n*7) : 1000);
        for (auto& x : data) x=rng();
        Queue q{};
        for (auto& x : q) x=rng();
        auto expected=q;
        auto ref=c;
        std::memcpy(m.ram(),data.data(),sizeof(data));
        m.fast_sq=expected.data();
        transfer(i,ref,m,false);
        std::memcpy(result.data(),m.ram(),sizeof(result));
        std::memcpy(m.ram(),data.data(),sizeof(data));
        m.fast_sq=q.data();
        transfer(i,c,m,true);
        assert(!std::memcmp(&ref,&c,sizeof(c)));
        assert(!std::memcmp(result.data(),m.ram(),sizeof(result)));
        assert(expected==q);
    }
    m.fast_sq=nullptr;
    std::puts("9,216 transfer comparisons passed, including aliasing and interrupt deadlines");
}

template<unsigned First, unsigned Count, bool Link, bool Save>
void check_stack(dream::BareMemory& m, std::mt19937& rng) {
    for (U mirror : {0x8d000000u,0x0d000000u,0xae000000u,0xce000000u}) {
        // Cross mirrors between aligned guest words, as required for SH-4 MOV.L.
        for (U pad : {0u,4u,8u,12u,16u,32u,0x100u}) {
            Ctx c{};
            for(auto& x:c.r) x=rng();
            c.r[15]=mirror+(Save ? pad : (pad ? 0x1000000-pad : 0));
            c.pr=rng();
            const U begin=c.r[15]-(Save ? 4*(Count+Link) : 0);
            U words[16],expected[16];
            for(U j=0;j<Count+Link;j++) {
                words[j]=rng();
                m.write32(begin+4*j,words[j]);
            }
            Ctx ref=c;
            auto& sp=ref.r[15];
            if constexpr(Save) {
                for(U i=First+Count;i>First;i--) { sp-=4; m.write32(sp,ref.r[i-1]); }
                if constexpr(Link) { sp-=4; m.write32(sp,ref.pr); }
            } else {
                if constexpr(Link) { ref.pr=m.read32(sp); sp+=4; }
                for(U i=First;i<First+Count;i++) { ref.r[i]=m.read32(sp); sp+=4; }
            }
            for(U j=0;j<Count+Link;j++) {
                expected[j]=m.read32(begin+4*j);
                m.write32(begin+4*j,words[j]);
            }
            m.fast_stores=pad!=32;
            m.refresh_ram_pages();
            stack_run<First,Count,Link,Save>(c,m);
            m.fast_stores=true;
            m.refresh_ram_pages();
            assert(!std::memcmp(&c,&ref,sizeof(ref)));
            for(U j=0;j<Count+Link;j++) assert(expected[j]==m.read32(begin+4*j));
        }
    }
}


// Run the exact, unmodified blocks against the same RAM and compare even
// scratch registers, signed lookups, the prefetch and unused stack words.
// RAM_REFERENCES
// PAIR_REFERENCES
void test_pairs(dream::BareMemory& m, std::mt19937& rng) {
    struct Pair {
        void (*reference)(Ctx&,dream::Memory&);
        bool (*fast)(Ctx&,dream::Memory&);
        unsigned address;
        int zero;
    };
    const Pair blocks[] = { // PAIR_CASES
    };
    constexpr U base = 0x8c100000;
    auto* ram = m.fast_ram + (base & 0xffffff);
    for (auto [reference,fast,address,zero] : blocks) {
        for (U i = 0; i < 256; ++i) {
            Ctx c{};
            for (auto& v : c.r) v = rng();
            for (auto& v : c.fr) v = u2f(rng());
            for (auto& v : c.xf) v = u2f(rng());
            c.fpscr = FPSCR_SZ;
            c.r[address] = base + 256 + (i & 3);
            if (fast == movie_queue) c.r[4] = 0xe0000000u + 32 * (i & 1);
            if (zero >= 0) c.fr[zero] = c.fr[zero+1] = 0;
            for (U j = 0; j < 512; j += 4) m.write32(base + j,rng());
            Queue q;
            for (auto& v : q) v = rng();
            Queue expected_queue = q;
            std::array<std::uint8_t,512> original, expected;
            std::memcpy(original.data(),ram,512);
            m.fast_sq = q.data();
            auto reject = [&](Ctx bad) {
                Ctx before = bad;
                assert(!fast(bad,m) && !std::memcmp(&before,&bad,sizeof(bad)));
                assert(!std::memcmp(original.data(),ram,512) && q == expected_queue);
            };
            Ctx bad = c;
            bad.r[address] = 0xe0000010;
            reject(bad);
            bad = c;
            bad.r[address] = fast == matrix_load || fast == movie_queue ? 0x8cfffff0 : 0x8d000010;
            reject(bad);
            if (zero >= 0) {
                bad = c;
                bad.fr[zero+1] = -0.0f;
                reject(bad);
            } else if (fast == movie_queue) {
                bad = c; bad.r[4] += 8;
                reject(bad);
                m.fast_sq = nullptr;
                reject(c);
            }
            Ctx ref = c;
            m.fast_sq = expected_queue.data();
            reference(ref,m);
            std::memcpy(expected.data(),ram,512);
            std::memcpy(ram,original.data(),512);
            m.fast_sq = q.data();
            assert(fast(c,m) && !std::memcmp(&ref,&c,sizeof(c)));
            assert(!std::memcmp(expected.data(),ram,512) && q == expected_queue);
            m.fast_sq = nullptr;
        }
    }
    std::puts("USA matrix, coefficient clear and store queue comparisons passed");
}

void test_ram_blocks(dream::BareMemory& m, std::mt19937& rng) {
    constexpr U base = 0x8c100000;
    for (U j = 0; j < 65536+255; ++j) m.write8(base + 0x18000 + j, rng());
    using Ref = void(*)(Ctx&,dream::Memory&);
    using Fast = bool(*)(Ctx&,dream::Memory&);
    struct Pair { Ref reference; Fast fast; const char* label; };
    const Pair blocks[] = { // RAM_CASES
    };
    for (const auto& [reference,fast,label] : blocks) {
        for (U n = 0; n < 256; ++n) {
            Ctx c{};
            auto& r = c.r;
            for (auto& v : r) v = rng();
            for (auto& v : c.fr) v = static_cast<int>(rng()) / 16777216.f;
            for (auto& v : c.xf) v = static_cast<int>(rng()) / 16777216.f;
            c.cycles = 32;
            c.next_event = 4096;
            c.fpscr = FPSCR_SZ;
            U a = base + (n % 4);
            for (U i = 0; i < 4096; i += 4) m.write32(base+i, rng());
            r[0] = base + 0x20000;
            r[5] = a + 0x100; r[6] = a + 0x300; r[7] = a + 0x500;
            r[3] = r[5]; r[12] = 8;
            if (fast == bounds_setup) {
                c.fpscr = 0;
                r[4] = a + 0x80;
                r[15] = a + 0x900;
            } else if (fast == movie_copy) {
                r[4] = a + 0xc00;
                r[6] = n % 2 ? 320 : 8;
            } else if (fast == movie_horizontal) {
                r[0] = a + 0xc00 - 8; r[1] = 8; r[6] = a + 0x40;
                for (U i = 1; i < 8; ++i) r[6+i] = i;
                r[14] = (n % 2 ? 320u : 9u) - 8;
            } else if (fast == movie_vertical || fast == movie_diagonal) {
                const U stride = n % 2 ? 320 : 9;
                r[1] = 8; r[6] = a + 0x41; r[7] = r[6] + stride;
                r[2] = m.read8(r[6]-1); r[3] = m.read8(r[7]-1);
                r[13] = a + 0xc00;
                r[14] = stride - (fast == movie_vertical ? 7 : 8);
            } else if (fast == movie_unpack) {
                r[3] = 8; r[4] = a + 0x40; r[11] = 31;
                r[12] = a + 0x200; r[13] = (n % 2 ? 320 : 8);
            } else if (fast == movie_matrix || fast == movie_columns || fast == movie_output) {
                for (U j = 0; j < 512; j += 4)
                    m.write32(a+j, f2u(static_cast<int>(rng()) / 16777216.f));
                if (fast == movie_matrix) {
                    for (U i = 1; i <= 4; ++i) r[i] = a + 16 * i;
                } else {
                    r[0] = a + 0x300; r[1] = a + 0x100; r[3] = a;
                    r[2] = fast == movie_columns ? 4 : 8;
                    for (U j = 8; j <= 14; ++j) r[j] = 16 * (j - 7);
                    constexpr U biases[] = {0x3f000000,0x7fc01234,0x7f800000,0xff800000,
                                            0x4f000000,0xcf000000,0x80000000,0x3f000000};
                    m.write32(r[7],biases[n % 8]);
                }
            }
            auto reject = [&](Ctx bad) {
                Ctx saved = bad;
                assert(!fast(bad,m) && !std::memcmp(&saved,&bad,sizeof(bad)));
            };
            std::array<std::uint8_t,4096> original, expected;
            auto* ram = m.fast_ram + (base & 0xffffff);
            std::memcpy(original.data(),ram,4096);
            m.fast_stores = false;
            reject(c);
            m.fast_stores = true;
            Ctx bad = c;
            if (fast == bounds_setup) bad.r[4] = bad.r[15] - 24;
            else if (fast == movie_matrix) bad.r[2] += 8;
            else if (fast == movie_copy) bad.r[6] = 7;
            else bad.next_event = bad.cycles + 1;
            reject(bad);
            bad = c;
            if (fast == bounds_setup) bad.r[6] = 0x8cfffffc;
            else if (fast == movie_matrix) bad.fpscr = 0;
            else if (fast == movie_copy) bad.r[4] = bad.r[5] + 0x20000000;
            else if (fast == movie_vertical || fast == movie_diagonal) bad.r[13] = bad.r[6] + 0x20000000;
            else if (fast == movie_horizontal) bad.r[0] = bad.r[6] + 0x20000000 - 8;
            else if (fast == movie_add || fast == movie_average || fast == movie_residual)
                bad.r[6] = bad.r[5] + 0x20000000;
            else bad.r[0] = 0x8cfffffe;
            reject(bad);
            assert(!std::memcmp(original.data(),ram,4096));
            if (fast == movie_columns || fast == movie_output || fast == movie_average ||
                fast == movie_residual || fast == movie_horizontal || fast == movie_vertical ||
                fast == movie_diagonal || fast == movie_unpack) {
                // Test both sides of the poll at each row. A partial fast
                // path leaves the polling row to the original translation.
                const U cost = fast == movie_columns ? 28 : fast == movie_output ? 62 :
                               fast == movie_average ? 74 : fast == movie_residual ? 98 :
                               fast == movie_horizontal ? 54 : fast == movie_vertical ? 69 :
                               fast == movie_diagonal ? 90 : 38;
                Ctx slow = c;
                slow.next_event = slow.cycles + (1 + n % (fast == movie_columns ? 3 : 7)) * cost
                                  + (n / 7) % 3 - 1;
                auto split = slow;
                reference(slow, m);
                std::memcpy(expected.data(), ram, 4096);
                std::memcpy(ram, original.data(), 4096);
                if (!fast(split, m)) reference(split, m);
                assert(!std::memcmp(&slow, &split, sizeof(slow)));
                assert(!std::memcmp(expected.data(), ram, 4096));
                // Resume from a stopped back edge, with the event handled.
                if (slow.pc && !slow.t) {
                    slow.next_event = split.next_event = 4096;
                    std::memcpy(expected.data(), ram, 4096);
                    reference(slow, m);
                    std::array<std::uint8_t,4096> completed;
                    std::memcpy(completed.data(), ram, 4096);
                    std::memcpy(ram, expected.data(), 4096);
                    assert(fast(split, m));
                    assert(!std::memcmp(&slow, &split, sizeof(slow)));
                    assert(!std::memcmp(completed.data(), ram, 4096));
                }
                std::memcpy(ram, original.data(), 4096);
            }
            Ctx ref = c;
            reference(ref,m);
            std::memcpy(expected.data(),ram,4096);
            std::memcpy(ram,original.data(),4096);
            assert(fast(c,m));
            if (std::memcmp(&ref,&c,sizeof(c)) || std::memcmp(expected.data(),ram,4096)) {
                std::fprintf(stderr,"%s case %u cycles %llu vs %llu\n",label,n,
                             (unsigned long long)ref.cycles,(unsigned long long)c.cycles);
                for (U i=0;i<16;++i) if (r[i]!=ref.r[i])
                    std::fprintf(stderr,"r%u expected %x got %x\n",i,ref.r[i],r[i]);
                std::abort();
            }
        }
    }
    std::puts("USA bounds and movie block comparisons passed");
}

int main() {
    dream::BareMemory m;
    m.fast_ram = m.ram(); m.fast_stores = true;
    m.refresh_ram_pages();
    std::mt19937 rng(0x5a12);
    test_pairs(m,rng);
    test_ram_blocks(m,rng);
    test_calculations(m,rng);
    test_submission(m,rng);
#ifndef ARMY_SUBMISSION_STANDALONE
    std::puts("4,096 direct FIFO comparisons passed, including scheduler and store queues");
#endif
    std::puts("4,096 projection, visibility and store-queue strip comparisons passed");
    test_normals(m,rng);
    std::puts("4,096 normal comparisons and 12,288 alias and device checks passed");
    test<First>(m,rng); test<Second>(m,rng);
    test<Continue>(m,rng); test<Last>(m,rng);
    test_colors<Tint>(m,rng); test_colors<Solid>(m,rng); test_colors<Clear>(m,rng);
    test_transfers(m);
    // STACK_CASES
    std::puts("Stack register runs passed across RAM aliases, boundaries and slow writes");
    std::puts("6,144 color loop comparisons passed");
    std::puts("16,384 vertex packets and 81,920 fallback checks passed");
}
"""


def verify_stack_runs(source):
    """Expand every stack helper back to the individual translated transfers."""
    folded = fold_stack(source)
    runs = set()
    original = 0
    previous = 0
    for call in re.finditer(r"    (army::stack_run<(\d+), (\d+), (true|false), (true|false)>)\(c, m\);\n", folded):
        assert source.startswith(folded[previous:call.start()], original)
        original += call.start() - previous
        previous = call.end()
        helper, first, count, link, save = call.groups()
        runs.add(helper)
        regs = ["c.pr"] if link == "true" else []
        regs += [f"c.r[{i}]" for i in range(int(first), int(first) + int(count))]
        assert len(regs) >= 3
        if save == "true":
            regs.reverse()
        for reg in regs:
            assert source.startswith("    // 0x", original)
            original = source.index("\n", original) + 1
            if save == "true":
                code = f"    c.r[15] -= 4; m.write32(c.r[15], {reg});\n"
            else:
                code = f"    {reg} = m.read32(c.r[15]); c.r[15] += 4;\n"
            assert source.startswith(code, original)
            original += len(code)
    assert source[original:] == folded[previous:]
    assert runs
    return sorted(runs)


if __name__ == "__main__":
    source = Path(sys.argv[1]).read_text()
    transform = source.split("L_0c01c924:\n", 1)[1].split("\n}\n", 1)[0]
    transform = transform.split("if (!resume_pc", 1)[0] + "}"
    for name, (_, _, _, code) in zip(("DIVISION","AFFINE","NORMALIZE","MATRIX","SPIN"), calculations(source)):
        driver = driver.replace("// "+name, code.replace("deliver_irq(c, m);","return;" if name=="SPIN" else "assert(false);"))
    refs, cases = [], []
    for i, (_, _, reg, code) in enumerate(divisions(source)):
        refs.append(f"static void steps_{i}(Ctx& c) {{\n{code}}}")
        cases.append(f"std::pair{{{reg}u, &steps_{i}}}")
    driver = driver.replace("// LIBRARY_STEPS", "\n".join(refs)).replace("LIBRARY_CASES", ", ".join(cases))
    *copies, (_, _, group) = transfers(source)
    driver = driver.replace("// MATERIAL_REFERENCE", group.split("L_0c020926:", 1)[0])
    references, cases = [], []
    for _, label, after, helper, body in ram_blocks(source):
        # Stop at the exact guest poll so tests can compare the intermediate
        # registers and RAM before continuing a partially processed block.
        code = body.replace("deliver_irq(c, m);", "return;")
        if after is None:
            code = code.split("if (!resume_pc", 1)[0] + "}"
        references.append(f"void ref_{label}(Ctx& c, dream::Memory& m) {{\nL_0c{label}:\n{code}\n}}")
        cases.append(f'{{ref_{label}, {helper}, "{label}"}},')
    driver = driver.replace("// RAM_REFERENCES", "\n".join(references))
    driver = driver.replace("// RAM_CASES", "\n".join(cases))
    references, cases = [], []
    for _, _, label, helper, body in pair_runs(source):
        references.append(f"void ref_{label}(Ctx& c, dream::Memory& m) {{\n{body}\n}}")
        address, zero = (5 if helper == "movie_queue" else 4), -1
        if helper.startswith("clear_pairs"):
            address, zero, _ = map(int, re.findall(r"\d+", helper))
        cases.append(f'{{ref_{label}, {helper}, {address}, {zero}}},')
    driver = driver.replace("// PAIR_REFERENCES", "\n".join(references))
    driver = driver.replace("// PAIR_CASES", "\n".join(cases))
    runs = verify_stack_runs(source)
    driver = driver.replace("// STACK_CASES", "\n".join(
        "    check_stack" + run[len("army::stack_run"):] + "(m, rng);" for run in runs))
    cases = []
    for i, (_, hook, code) in enumerate(copies):
        code = code.replace("deliver_irq(c, m);", "return;")
        cases.append(f"case {i}: {{\nL_0c{TRANSFERS[i][0]}:\n    if (fast) {hook}\n{code}break; }}")
    driver = driver.replace("// TRANSFER_REFERENCE", "\n".join(cases))
    group = group.replace("L_0c020cc2:", "L_0c020cc2: if (c.r[14] == last) return;")
    for name in ("fn_0c109720", "fn_0c01fe24"):
        group = group.replace(name + "(c, m); if (m.guest_return_pending) return;", "assert(false);")
    driver = driver.replace("// GROUP_REFERENCE", group.replace("deliver_irq(c, m);","assert(false);"))
    projection, visibility, strip = [body for _, _, body in submission_blocks(source)]
    driver = driver.replace("// FIFO_REFERENCE", strip.replace("deliver_irq(c, m);", "assert(false);"))
    # Model PREF to RAM, including the two independent store queues.
    strip = strip.replace("m.sq_flush(c.r[12]);",
                          "std::memcpy(m.fast_ram + (c.r[12] & 0xffffe0u), "
                          "m.fast_sq + ((c.r[12] >> 2) & 8), 32);")
    strip = strip.replace("deliver_irq(c, m);", "assert(false);")
    driver = driver.replace("// TRANSFORM", transform).replace("// PROJECT", projection)
    driver = driver.replace("// VISIBILITY", visibility).replace("// SUBMIT", strip)
    refs = [f"case {name}: {{\n{body}break; }}" for _, _, name, body in packets(source)]
    colors = []
    for _, mode, body in loops(source):
        # Stop before the IRQ poll on the taken back edge.
        core = body[:body.index("if (c.t) { c.cycles += 1;")]
        colors.append(f"case {mode}: {{\n{core}if (c.t) ++c.cycles; break; }}")
    driver = driver.replace("// NORMAL_REFERENCE", normal_block(source)[2])
    driver = driver.replace("// COLOR_REFERENCE", "\n".join(colors))
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder) / "test"
        flags = ["-DDREAM_RAM_PAGES"]
        libs = []
        if len(sys.argv) == 3:
            # Optional Linux host build with CMAKE_CXX_FLAGS=-DDREAM_RAM_PAGES.
            host = Path(sys.argv[2])
            if "CMAKE_CXX_FLAGS:STRING=-DDREAM_RAM_PAGES" not in (host / "CMakeCache.txt").read_text().splitlines():
                raise ValueError("Configure host tests with CMAKE_CXX_FLAGS=-DDREAM_RAM_PAGES")
            # The synthetic transform has no interrupt or return handler.
            driver = driver.replace("fn_0c01c924(c, m); if (m.guest_return_pending) return;",
                                    "fn_0c01c924(c, m);")
            chd = host / "third_party/libchdr"
            libs = [host / "runtime/libdream_runtime.a", chd / "libchdr-static.a",
                    *sorted(chd.glob("deps/*/*.a"))]
        else:
            flags += ["-DARMY_SUBMISSION_STANDALONE", "-DDREAM_GUEST_RETURNS"]
        subprocess.run(["c++", "-std=c++20", "-O2", "-ffp-contract=off", "-frounding-math",
                        *flags, "-I", here, "-I", runtime, here / "usa_normals.cpp",
                        here / "usa_submission.cpp", here / "usa_calculations.cpp", here / "usa_movie.cpp", here / "usa_transfers.cpp", "-x", "c++", "-", "-x", "none",
                        *libs, "-o", exe], check=True,
                       input=driver.replace("// REFERENCE", "\n".join(refs)), text=True)
        subprocess.run([exe], check=True)
