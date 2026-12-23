# __ENCODING__ of a UTF-8 source, and a \x escape in one.
p __ENCODING__, __ENCODING__.class, __ENCODING__ == Encoding::UTF_8, defined?(__ENCODING__)
p "\xFC".encoding, "caf\xC3\xA9"
def enc = __ENCODING__
p enc, [1].map { __ENCODING__ }, eval("__ENCODING__")
