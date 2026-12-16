"""Specialize the USA scheduler's relocated RTE stubs for guest-return builds."""
from hashlib import sha256
from pathlib import Path
import sys


def specialize(source):
    # These two stubs end at RTE. The relocated unit also checks pending
    # returns after its indirect call. Require that exact translation.
    if sha256(source.encode()).hexdigest() != "0885114a66512d7f7bd4f15fe32bdd5daaf9a5395eb4ad01e28232810748e541":
        raise ValueError("USA relocated scheduler translation changed")
    return source.replace(
        "if (rte(c, m)) return; nonlocal_return(c, m, c.pc);",
        "if (rte(c, m)) return; "
        "if (m.allow_guest_return) { m.guest_return_pending = true; return; } "
        "nonlocal_return(c, m, c.pc);")


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(specialize(Path(sys.argv[1]).read_text()))
