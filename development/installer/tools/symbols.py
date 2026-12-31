"""Decode the two nm representations of ELF32 MIPS kernel addresses."""


def address(text):
    n = int(text, 16)
    if 0 <= n <= 0xffffffff:
        return n
    # Debian binutils 2.40 prints sign-extended KSEG symbols.
    if 0xffffffff80000000 <= n <= 0xffffffffffffffff:
        return n & 0xffffffff
    raise ValueError(f'Not a MIPS32 address: {text}')
