from scripts.monitor_no_reset import open_monitor


class NativeUsbModel:
    def __init__(self, **kwargs):
        self._dtr = self._rts = True
        self.hw_dtr = self.hw_rts = True
        self.is_open = False
        self.resets = 0

    @property
    def dtr(self):
        return self._dtr

    @dtr.setter
    def dtr(self, value):
        self._dtr = value
        if self.is_open:
            self.apply_dtr(value)

    def apply_dtr(self, value):
        if self.hw_dtr and not value and self.hw_rts:
            self.resets += 1
        self.hw_dtr = value

    @property
    def rts(self):
        return self._rts

    @rts.setter
    def rts(self, value):
        self._rts = value
        if self.is_open:
            self.hw_rts = value

    def open(self):
        self.is_open = True
        # pyserial POSIX applies DTR before RTS when opening.
        self.apply_dtr(self._dtr)
        self.hw_rts = self._rts

    def close(self):
        self.is_open = False


def test_legacy_low_low_open_triggers_reset_but_official_order_does_not():
    old = NativeUsbModel()
    old.dtr = old.rts = False
    old.open()
    assert old.resets == 1  # Establish that the regression model detects the old failure.
    new = open_monitor("test-native-usb", NativeUsbModel)
    assert new.is_open and new.resets == 0
    assert not new.hw_dtr and not new.hw_rts


def test_open_failure_closes_connection():
    import pytest

    connection = NativeUsbModel()

    def fail():
        connection.is_open = True
        raise OSError("test")

    connection.open = fail
    with pytest.raises(OSError):
        open_monitor("test", lambda **kwargs: connection)
    assert not connection.is_open
