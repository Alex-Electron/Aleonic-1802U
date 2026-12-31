"""PL2303 line coding checks with no physical USB access."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pl2303 import check, HOST


class Adapter:
    rate = (115200).to_bytes(4, 'little') + bytes([0, 0, 8])
    writes = 0

    def libusb_control_transfer(self, handle, kind, cmd, value, index, buf, size, timeout):
        assert size == 7 and value == index == 0
        if (kind, cmd) == (0xa1, 0x21):
            buf.raw = self.rate
        else:
            assert (kind, cmd) == (0x21, 0x20) and buf == HOST
            self.rate = buf
            self.writes += 1
        return 7


adapter = Adapter()
check(adapter, None, lambda: False)
assert adapter.writes == 0
check(adapter, None, lambda: True)
check(adapter, None, lambda: True)
assert adapter.writes == 1
print('PASS adapter read, confirm and verify')
