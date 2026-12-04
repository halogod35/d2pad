# verify_exports.py - compare d2pad's export table with the original ijl11.dll:
# PE32 i386 DLL, same DLL name, ordinal base, ordinals and names, relocations present.
# Needs the pefile package (pip install pefile).
#
#   python tests/verify_exports.py <d2pad ijl11.dll> <original ijl11.dll>
import sys
import pefile

if len(sys.argv) != 3:
    sys.exit("usage: python verify_exports.py <d2pad ijl11.dll> <original ijl11.dll>")
proxy, orig = sys.argv[1], sys.argv[2]

def info(p):
    pe = pefile.PE(p)
    e = pe.DIRECTORY_ENTRY_EXPORT
    return (pe.FILE_HEADER.Machine, pe.OPTIONAL_HEADER.Magic, bool(pe.FILE_HEADER.Characteristics & 0x2000),
            pe.get_string_at_rva(e.struct.Name), e.struct.Base,
            sorted((s.ordinal, s.name, s.forwarder) for s in e.symbols), hasattr(pe, "DIRECTORY_ENTRY_BASERELOC"))

a, b = info(proxy), info(orig)
print("proxy :", a[:5], "relocs=%s" % a[6])
for s in a[5]:
    print("   ", s)
ok = a[0] == 0x14c and a[1] == 0x10b and a[2] and a[3:6] == b[3:6] and a[6]
print("PE32 i386 DLL, same dll name/base/ordinals/names as original, relocs present:", "OK" if ok else "MISMATCH")
sys.exit(0 if ok else 1)
