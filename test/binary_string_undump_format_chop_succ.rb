# a BINARY String stays BINARY through undump (the dumped encoding) and format
# (a %s argument), and chop and succ step its bytes, not UTF-8 characters:
# chop drops one byte, succ carries 0xFF to 0x00 with a 0x01 prepended. They
# answered UTF-8, or read the bytes as UTF-8 characters.
p "\xFF".b.dump.undump.encoding
p format("%s", "\xAF".b).encoding
p ("%s" % "\xAF".b).encoding
p "a\xAF".b.chop
p "\xAF\xA0".b.chop
p "a\xFF".b.succ
p "\xFF".b.succ
p "ab".b.prepend("p").encoding
p "a\xFF".b.dump.undump == "a\xFF".b
