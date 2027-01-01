"""Runs a program made from plugin/home.c, plugin/paf.c and tests/home_mock.c: run_home.py FILE"""
import sys
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_C1_C0_2, UC_ARM_REG_FPEXC

failed = 0
for how in "TKDWSOFBPX-":
    u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    u.mem_map(0x81000000, 0x400000)
    elf = ELFFile(open(sys.argv[1], "rb"))
    for s in elf.iter_segments():
        if s["p_type"] == "PT_LOAD":
            u.mem_write(s["p_vaddr"], s.data())
    entry = elf.get_section_by_name(".symtab").get_symbol_by_name("test_main")[0]["st_value"]
    u.reg_write(UC_ARM_REG_C1_C0_2, u.reg_read(UC_ARM_REG_C1_C0_2) | 0xF00000)
    u.reg_write(UC_ARM_REG_FPEXC, 0x40000000)

    def svc(u, n, _):
        a, s = u.reg_read(UC_ARM_REG_R0), b""
        while (c := bytes(u.mem_read(a, 1))) != b"\0":
            s, a = s + c, a + 1
        print(s.decode(), end="")
    u.hook_add(UC_HOOK_INTR, svc)
    print(how, end=": ")
    end = 0x813FF000
    u.reg_write(UC_ARM_REG_SP, 0x813F0000)
    u.reg_write(UC_ARM_REG_LR, end)
    u.reg_write(UC_ARM_REG_R0, ord(how))
    u.emu_start(entry, end, timeout=50_000_000)
    if u.reg_read(UC_ARM_REG_PC) != end:
        sys.exit("ran out of time")
    failed += u.reg_read(UC_ARM_REG_R0)
sys.exit(failed != 0)
