"""Check the line coding of one PL2303 while Web Serial owns its serial port."""
import ctypes as c
import ctypes.util
import sys
import time

HOST = (921600).to_bytes(4, 'little') + bytes([0, 0, 8])


def read_rate(usb, handle):
    buf = c.create_string_buffer(7)
    if usb.libusb_control_transfer(handle, 0xa1, 0x21, 0, 0, buf, 7, 750) != 7:
        raise RuntimeError('Cannot read PL2303 line coding')
    return buf.raw


def check(usb, handle, confirm):
    before = read_rate(usb, handle)
    print('PL2303 ·', int.from_bytes(before[:4], 'little'), 'baud')
    if before == HOST:
        print('921600 8N1 OK')
        return
    if not confirm():
        return
    if usb.libusb_control_transfer(handle, 0x21, 0x20, 0, 0, HOST, 7, 750) != 7:
        raise RuntimeError('PL2303 rejected 921600')
    time.sleep(.15)
    if read_rate(usb, handle) != HOST:
        raise RuntimeError('PL2303 did not retain 921600 8N1')
    print('921600 8N1 OK')


def main():
    from serial.tools.list_ports import comports
    if sys.platform != 'darwin':
        raise SystemExit('This helper is for macOS.')
    cables = [p for p in comports() if (p.vid, p.pid) == (0x067b, 0x2303)]
    if len(cables) != 1:
        raise SystemExit('Connect exactly one PL2303 programming cable.')
    lib = ctypes.util.find_library('usb-1.0')
    if not lib:
        raise SystemExit('libusb not found')
    usb = c.CDLL(lib)
    usb.libusb_open_device_with_vid_pid.restype = c.c_void_p
    if usb.libusb_init(None):
        raise SystemExit('libusb initialization failed')
    try:
        handle = c.c_void_p(usb.libusb_open_device_with_vid_pid(None, 0x067b, 0x2303))
        if not handle:
            raise SystemExit('Cannot access PL2303')
        try:
            def confirm():
                return '--set-host' in sys.argv and input(
                    'Aleonic HOST only. Type 921600 to set adapter speed: ').strip() == '921600'
            check(usb, handle, confirm)
        finally:
            usb.libusb_close(handle)
    finally:
        usb.libusb_exit(None)


if __name__ == '__main__':
    main()
