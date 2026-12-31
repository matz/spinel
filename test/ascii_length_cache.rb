# appends that take a buffer from 7-bit to not and back, with its length
# read in between
b = +""
b << "abc"; p b.size
b << "é"; p b.size, b.bytesize
b << "def"; p b.size, b.length
b.replace("xyz"); p b.size
b << "日本"; p b.size, b.bytesize
b.clear; b << "q"; p b.size, b
c = +"日本語"
p c.size
c << "!"; p c.size
c << "語"; p c.size, c.bytesize, c
