"""Specialize USA vertex packets and color loops in a private translation."""
from hashlib import sha256
from pathlib import Path
import sys
import re

# Match only the single-precision, 32-bit FMOV variant. Pin the entire emitted
# sequence, including the instruction addresses, so a new translation fails
# closed instead of silently applying a stale register contract.
PACKETS = {
    "0c020a4a": [
        ("First", "22a3e9912fe8d5b3ba131e15e04145c2f3a020b85454d6760e9fde120aedb740"),
        ("Second", "586bcaf4d382b5015a7946b52262f7915f1cbfd28e1273a1ed899c5bf904b7e1"),
    ],
    "0c020b9a": [("Continue", "4edec9e46e2d23ed67e5abadd39a8b64e6507e202769953a9ec17e049aafb3ed")],
    "0c020c34": [("Last", "7f6a6e2749e44245df8aa96dba0db349b2a9cf2b731ed6130bc833b81e56de06")],
}
FLUSH = "    if ((c.r[12] & 0xfc000000u) == 0xe0000000u) m.sq_flush(c.r[12]); /* else cache hint */\n"


def packets(source):
    for label, runs in PACKETS.items():
        marker = f"L_{label}:\n"
        start = source.index(marker + f"    // block 0x{label} fp mode pr=0 sz=0\n") + len(marker)
        for name, digest in runs:
            end = source.index(FLUSH, start)
            block = source[start:end]
            if sha256(block.encode()).hexdigest() != digest:
                raise ValueError(f"USA vertex code changed at {label} ({name})")
            yield start, end, name, block
            start = end + len(FLUSH)


LOOPS = [
    ("0c0201dc", "0c020234", "Tint", "06e168b2fea037ddfb62ecf9ff08c5ae315611db9afcff2442c1cb4ad41973a5"),
    ("0c02025e", "0c020278", "Solid", "5cbf7aa1149573c48ac780706851f09b75e9594324893b25f2639c425a949d91"),
    ("0c0202f4", "0c02030a", "Clear", "759f44c665fec24da57386f90d05ec8f487365e747c2d6aec9e9dc95853b4513"),
]


def loops(source):
    for label, after, mode, digest in LOOPS:
        marker = f"L_{label}:\n"
        start = source.index(marker + f"    // block 0x{label} fp mode pr=0 sz=0\n") + len(marker)
        body = source[start:source.index(f"L_{after}:\n", start)]
        if sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"USA color loop changed at {label}")
        yield start, mode, body


def normal_block(source):
    marker = "L_0c0203c8:\n"
    start = source.index(marker + "    // block 0x0c0203c8 fp mode pr=0 sz=0\n") + len(marker)
    end = source.index("L_0c020502:\n", start)
    body = source[start:end]
    if sha256(body.encode()).hexdigest() != "dfcd2f2a52b1c9cc940166acdc30697686a7a9a5d86c31551d963cec60c33913":
        raise ValueError("USA normal accumulation code changed at 0c0203c8")
    return start, end, body


# These fast paths skip whole runs of instructions. Verify the original
# blocks before decorating the copy, including the transform subroutine.
SUBMISSION = [
    ("0207ec", "02086c", "0d1677ec38e1b3b1b9b3e27f549376417f32ef0e0a3f7b05d3cc3e2db176e0d4",
     "if (army::project_run(c, m)) goto L_0c02086c;"),
    ("02092a", "02099c", "a0c90be60125097f896d57e5c2a209ce57fef153fdd194a8e61b1d30c9536350",
     "switch (army::visibility(c, m)) { case 1: goto L_0c02099c; case 2: goto L_0c020cc2; }"),
    ("020a4a", "020cc2", "cae44d4bde6a5f45872a3b70784f5fd2d0f8f4984e5a5d035512ac6853352161",
     "if (army::submit_strip(c, m)) goto L_0c020cc2;"),
]


def submission_blocks(source):
    advance = source.split("L_0c02086c:\n", 1)[1].split("L_0c02087e:", 1)[0]
    if sha256(advance.encode()).hexdigest() != "a79a4de1afae7ee69207b11977f13dd157f16dfc1d143babcc639d6d314b9f77":
        raise ValueError("USA projection loop changed at 0c02086c")
    transform = source.split("L_0c01c924:\n", 1)[1].split("\n}\n", 1)[0]
    if sha256(transform.encode()).hexdigest() != "90dc579877711175d3c6f9ce4c8188b45d153f7b7780fc108a7eef0cd973989b":
        raise ValueError("USA transform changed at 0c01c924")
    for label, after, digest, hook in SUBMISSION:
        marker = f"L_0c{label}:\n"
        start = source.index(marker + f"    // block 0x0c{label} fp mode pr=0 sz=0\n") + len(marker)
        body = source[start:source.index(f"L_0c{after}:\n", start)]
        if sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"USA submission changed at 0c{label}")
        yield start, hook, body


# The library quotient and remainder routines share the same 32 steps.
# Keep the signed setup, final rotate, correction and cycle charges intact.
DIVISIONS = [
    ("013a5a", "013ada", 3, "d6766dabb229ba58b2bea009cc2abd9bdb20677799955aec3d4882db108efb62"),
    ("013b06", "013b86", 2, "faec88c40e3adb9fa57240b2a026cdc99f808ea316f1b46ec44d8df1e6b7fc80"),
    ("013c0a", "013c8a", 3, "2121d38deb9b42d2d075a088d8fbccc9303f1f450e116fbe79dafb289ebb891f"),
]


def divisions(source):
    for first, last, reg, digest in DIVISIONS:
        start = source.index(f"    // 0x0c{first}: rotcl r1\n")
        end = source.index(f"    // 0x0c{last}:", start)
        body = source[start:end]
        if sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"USA division changed at 0c{first}")
        yield start, end, reg, body


CALCULATIONS = [
    ("01066e", "    // 0x0c0106fa: div0s r3,r0", "a128486c00763f326d758b8a084779b4a4d8f166b375c533cf6b74527b66dcec",
     "if (army::positive_division(c)) goto army_div_tail;"),
    ("01f27a", "L_0c01f336:", "6b9f77b244ee4c50a2c53420d5feab790bc04ded03740ac51f43bbdc7a990dbb",
     "if (army::affine_row(c, m)) goto L_0c01f336;"),
    ("020566", "L_0c0205ae:", "85a3b9a8dc9b2f18f99b81fc770b22241aade96be2a75fd6aac6d32075cb6958",
     "switch (army::normalize(c, m)) { case 1: goto L_0c0205c8; case 2: goto L_0c0205ba; case 3: goto L_0c0205ae; }"),
    ("022688", "L_0c0226f2:", "ead93e35435f8bab5b08c8d4f1063d240cdb3bba307fcfe84be999f44778b94c",
     "if (army::matrix_row(c, m)) goto L_0c0226f2;"),
    ("03567a", "L_0c035680:", "5685b80e8615260a1326c1b00fdd5629f76b8ad8426a3dda6d244162f680c5e7",
     "army::movie_spin(c);"),
]


def calculations(source):
    for label, stop, digest, hook in CALCULATIONS:
        marker = f"L_0c{label}:\n"
        start = source.index(marker) + len(marker)
        end = source.index(stop, start)
        block = source[start:end]
        if sha256(block.encode()).hexdigest() != digest:
            raise ValueError(f"USA calculation changed at 0c{label}")
        yield start, end, hook, block


TRANSFERS = [
    ("0109b6", "0109c2", "91bc31c21825a0cb6dbc435ea2ede1784036488d5d7e1a6a8d1a58a6dfce027e",
     "army::copy_run(c, m, 4, 5, 7, 6);"),
    ("0109ca", "0109d6", "8d54927ee6667e516b0bbd1ee3d099395818c78e60eb6a5de74751fc7df6accb",
     "army::copy_run(c, m, 2, 5, 7, 6);"),
    ("0109de", "0109ea", "ae53485de0e7912026a6a3c3164cd602751561c3bbf09c644006cf40b8dc3f1b",
     "army::copy_run(c, m, 1, 0, 7, 6);"),
    ("010a08", "010a12", "16a384249b9bfa7dd4919a3fdbb37220ffd0a74db9d78d21dd4e3d3958805314",
     "army::copy_run(c, m, -4, 7, 5, 5);"),
    ("010a1c", "010a26", "c5ce4b50c759bcca971a43289d47bfcee91776b0b55b6b22130309f913256660",
     "army::copy_run(c, m, -2, 5, 7, 5);"),
    ("010a2e", "010a38", "ee76b9232332b751ce00b23d10ab418df5622fed3f4baf63e7b2e3ceb3232396",
     "army::copy_run(c, m, -1, 7, 5, 5);"),
    ("010a92", "010a9c", "10ade08a797527c3463f13b70f7b1280bae827730313653fd6228a0a64fe618e",
     "army::fill_run(c, m);"),
    ("109730", "10973a", "0f9a039d1aea87c3a81a7b2f50c8335aae954b0e1a048c3cbfb951a8217cd010",
     "army::copy_run(c, m, 8, 5, 4, 5);"),
    ("109744", "10974e", "43b99895c937a9655f0f5f2e2cf9f28cda24b0216ad8b240c7e9ba32eb1a0a48",
     "army::copy_run(c, m, 4, 5, 4, 5);"),
    ("0208fc", "020d8a", "8bc45bfc6863e399ccb8c837b4853ddd52740f426d55da12bdcef6144f891592",
     "switch (army::submit_group(c, m)) { case 1: goto L_0c020cc2; case 2: goto L_0c020926; }"),
]


def transfers(source):
    for label, stop, digest, hook in TRANSFERS:
        marker = f"L_0c{label}:\n"
        start = source.index(marker) + len(marker)
        end = source.index(f"L_0c{stop}:", start)
        block = source[start:end]
        if sha256(block.encode()).hexdigest() != digest:
            raise ValueError(f"USA transfer changed at 0c{label}")
        yield start, hook, block


# Match only consecutive guest pushes/pops within one straight-line block.
# A label, cycle charge, poll, delay-slot annotation or other instruction
# ends the run. Only the usual ascending register layout can use memcpy.
def fold_stack(source):
    reg = r"c\.(?:r\[(?:[0-9]|1[0-4])\]|pr)"
    comment = r"    // 0x[0-9a-f]+: (?:mov\.l|sts\.l|lds\.l) [^\n()]+\n    "
    push = comment + r"c\.r\[15\] -= 4; m\.write32\(c\.r\[15\], " + reg + r"\);\n"
    pop = comment + reg + r" = m\.read32\(c\.r\[15\]\); c\.r\[15\] \+= 4;\n"

    def fold(match, save):
        block = match.group()
        words = re.findall(reg, block)
        if save:
            words.reverse()
        link = words[0] == "c.pr"
        regs = words[int(link):]
        if not regs or "c.pr" in regs:
            return block
        first = int(regs[0][4:-1])
        if regs != [f"c.r[{i}]" for i in range(first, first + len(regs))]:
            return block
        args = f"{first}, {len(regs)}, {str(link).lower()}, {str(save).lower()}"
        return f"    army::stack_run<{args}>(c, m);\n"

    for pattern, save in ((push, True), (pop, False)):
        source = re.sub("(?:" + pattern + "){3,}", lambda m: fold(m, save), source)
    return source


# Some movie routines are called with SZ set at entry. The specialized
# translation assumes SZ clear there, so patch the dynamic variant only.
# Include the mode and every branch, delay slot and poll in the digest.
RAM_BLOCKS = [
    ("13bc0c", None, "? sz=?", "movie_copy",
     "f41b2e1afbca504fcc875f11411634977fa6e6cba41ff327af73d1de3f97f732"),
    ("13bc74", "13bcfe", "? sz=?", "movie_vertical",
     "b4dbec3438edebe2c910932dc79e09229b820f9e96aedbea14deff9b3029a402"),
    ("13bd2c", "13bd98", "? sz=?", "movie_horizontal",
     "a45754353614b06838689917efe34d9b526aaa6d51b80c9e4ae8e68397e7ce03"),
    ("13bdc0", "13be74", "? sz=?", "movie_diagonal",
     "ef271d8646ca41767ea1f5a12eb3879c2a7b17bd0955a505262db32b755b670f"),
    ("062114", "0621fa", "0 sz=0", "bounds_setup",
     "07fec8856b5c3bddf2db3f17e364461351af1fbd123456f92d2c9390b8fc9493"),
    ("13ad82", "13ade2", "? sz=?", "movie_matrix",
     "030461551304f2c716e40e90da9af546ecd0a0a558cdebd331ba8d290343d8d6"),
    ("13aed2", "13af32", "? sz=?", "movie_matrix",
     "e9970050687c9059caf28d4ff9f6166a6cc58460aaa3065f484f05f7a9d46cb9"),
    ("13ae1a", "13ae52", "? sz=?", "movie_columns",
     "8019a1a0ccf9d6ec130706b376ea3bd5573a434b0380a206f820ce79d786602d"),
    ("13ae56", "13ae8e", "? sz=?", "movie_columns",
     "649a590886a45a6252bbfe2a6f97fbf57cbd5785bf575f09d7504c23a4b14125"),
    ("13af72", "13afee", "? sz=?", "movie_output",
     "db2e94817a80fc453fa43a2faf9469f654bb40884d5280297f3cbf9f0d55c2d4"),
    ("13b970", "13ba04", "0 sz=1", "movie_average",
     "34d6ff2e8debd0487b5f8c3b8103ed7a02ba4845453e468eb532f5d7ada69aa1"),
    ("13ba08", "13bacc", "0 sz=1", "movie_residual",
     "99f8b921703e2b59f9236660e0e3d4573bf90098523a3d908d3a21c200196ad3"),
    ("13b616", "13b694", "0 sz=1", "movie_add",
     "e7f145ca0d39545acd3bf533fccc17a5e5a5e3e05373da59e43b285b1b546200"),
    ("13b552", "13b59e", "0 sz=1", "movie_unpack",
     "a5eb8fd02a568f510b23586e467258bb5822700f172441abcbd739973e7b7200"),
]


def ram_blocks(source):
    for label, after, mode, helper, digest in RAM_BLOCKS:
        marker = f"L_0c{label}:\n"
        start = source.index(marker + f"    // block 0x0c{label} fp mode pr={mode}\n") + len(marker)
        # A leaf with no intermediate poll can also cover the final RTS.
        end = f"L_0c{after}:" if after else "\n}\n"
        body = source[start:source.index(end, start)]
        if sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"USA RAM block changed at 0c{label}")
        yield start, label, after, helper, body


# Each run ends before the original PREF, branch or mode change.
PAIR_RUNS = [
    ("01c52a", "01c53a", "matrix_load",
     "f34c8408af17d78307bc9cb938563568fb28e79ef235af686653b9f8ada564c3"),
    ("01c542", "01c552", "matrix_save",
     "c3f67beb6113de0f0a5a36020ce3dcacccf3c6fc80012a1f411641bad2b9f4dd"),
    ("13ad10", "13ad30", "clear_pairs<5, 0, 16>",
     "81f27807ba0dbd965b9ba42d12554d9b8e0eba8d0fdacbf9f423322978014e5d"),
    ("13b1c4", "13b204", "clear_pairs<13, 4, 32>",
     "76a5e356d6441781358b8e1bb47cff85cae0a5506924db31145c22b8f3137ce5"),
    ("13b4e6", "13b520", "clear_pairs<1, 4, 29>",
     "1d636bef8d76e43e44ab15190bda669eb9e9dacb6dffb03a21e4a3190557da2a"),
    ("13b698", "13b6ae", "movie_queue",
     "d8dbb263a250fbb9bf8a6a9cdb169a4ea32b235f97e46f08fb1074e5750d7648"),
    ("13b6b2", "13b6c8", "movie_queue",
     "157d4e06142aa0e29b260c8ca5a84b0de53320d759a292a2ee5d767a1388ed2e"),
    ("13bace", "13bae4", "movie_queue",
     "7ab65e3080e49fae795a123d62595d27baacffa834c61d406ada58b912dc9633"),
    ("13bae8", "13bafe", "movie_queue",
     "8e76505a37ae2f4a9217b11bc29b0af1194444d548f0f1017ccda59afe6e91fe"),
]


def pair_runs(source):
    for label, after, helper, digest in PAIR_RUNS:
        start = source.index(f"    // 0x0c{label}: ")
        end = source.index(f"    // 0x0c{after}: ", start)
        body = source[start:end]
        if sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"USA paired moves changed at 0c{label}")
        yield start, end, label, helper, body


def specialize(source, guest_polls=False):
    patches = []
    for start, end, reg, body in divisions(source):
        patches.append((start, end, f"    if (!army::divide_steps(c, {reg})) {{\n" + body + "    }\n"))
    for start, end, _, helper, body in pair_runs(source):
        patches.append((start, end, f"    if (!army::{helper}(c, m)) {{\n" + body + "    }\n"))
    for start, _, after, helper, _ in ram_blocks(source):
        done = f"goto L_0c{after}" if after else "return"
        patches.append((start, start, f"    if (army::{helper}(c, m)) {done};\n"))
    for start, hook, _ in transfers(source):
        patches.append((start, start, f"    {hook}\n"))
    for start, end, hook, _ in calculations(source):
        patches.append((start, start, f"    {hook}\n"))
        if "army_div_tail" in hook:
            patches.append((end, end, "army_div_tail:\n"))
    for start, mode, _ in loops(source):
        patches.append((start, start, f"    army::colors<army::{mode}>(c, m);\n"))
    start, end, body = normal_block(source)
    patches.append((start, end, "    if (!army::accumulate_normal(c, m)) {\n" + body + "    }\n"))
    for start, hook, _ in submission_blocks(source):
        patches.append((start, start, f"    {hook}\n"))
    for start, end, name, block in packets(source):
        patches.append((start, end, f"    if (!army::vertex<army::{name}>(c, m)) {{\n" +
                        block + "    }\n"))
    result = ['#include "usa_geometry.h"\n']
    prev = 0
    for start, end, replacement in sorted(patches):
        if start < prev:
            raise ValueError("Overlapping USA geometry patches")
        result += [source[prev:start], replacement]
        prev = end
    result.append(source[prev:])
    output = "".join(result)
    if guest_polls:
        if "m.guest_return_pending" not in output or output.count("deliver_irq(") != output.count("deliver_irq(c, m);"):
            raise ValueError("USA guest-return poll contract changed")
        output = output.replace("deliver_irq(c, m);", "if (deliver_guest_irq(c, m)) return;")
        # A task restore outside an interrupt has already restored SPC and
        # SSR. Propagate that PC through translated callers like an RTS.
        # Active interrupt frames and native boundaries retain their guards.
        restore = "if (rte(c, m)) return; nonlocal_return(c, m, c.pc);"
        if output.count(restore) != 7:
            raise ValueError("USA task restore contract changed")
        output = output.replace(restore,
            "if (rte(c, m)) return; "
            "if (m.allow_guest_return) { m.guest_return_pending = true; return; } "
            "nonlocal_return(c, m, c.pc);")
        # Mach-O has no ELF --wrap. Insert the guarded wait directly at
        # the single call site in the private USA translation.
        call = "c.pc = 0x0c10cd1au; call_guest_indirect(c, m, target);"
        if output.count(call) != 1:
            raise ValueError("USA wait site changed")
        output = output.replace(call, "c.pc = 0x0c10cd1au; army::batch_wait(c, m, target); call_guest_indirect(c, m, target);")
    return fold_stack(output)


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(specialize(Path(sys.argv[1]).read_text(), "--guest-polls" in sys.argv[3:]))
