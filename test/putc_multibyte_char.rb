# putc of a String writes its first character: each byte of a multibyte
# one, one byte of a binary String or an invalid sequence, and a NUL.
def nl = puts
putc("é"); putc("日本"); putc("\u{1F600}!"); putc("ab"); putc(""); nl
["é", 65, "日x", 66.9].each { |x| putc(x) }
nl
$stdout.putc("é"); STDOUT.putc("日本"); $stdout.putc(321); $stdout.putc(""); nl
[$stdout, 1][0].putc("é")
nl
s = +"ñz"
p putc(s).equal?(s)
s << "x"
p $stdout.putc(s)

r, w = IO.pipe
w.putc("é"); w.putc("日本"); w.putc("é".b); w.putc("\xE3\x81"); w.putc("\0a"); w.putc("")
[w, 1][0].putc(["ü", 1][0])
w.close
p r.read.bytes

r, w = IO.pipe
old = $stdout.dup
$stdout.reopen(w)
putc("é".b); putc("\xE3\x81"); putc("\0a"); putc(["\0b", 1][0])
$stdout.flush
$stdout.reopen(old)
w.close
p r.read.bytes

# one byte of a US-ASCII or a binary String
def one(s)
  r, w = IO.pipe
  w.putc(s)
  [w, 1][0].putc([s, 1][0])
  w.putc(s.dup)
  w.close
  r.read.bytes
end
p one("é".dup.force_encoding("US-ASCII")), one("é".dup.force_encoding(Encoding::US_ASCII))
p one("é".dup.force_encoding("BINARY")), one("é".b)
["US-ASCII", "BINARY", "UTF-8"].each { |e| p one("é".dup.force_encoding(e)) }
t = "é".dup.force_encoding("US-ASCII")
p one(t), one(t.force_encoding("UTF-8"))

r, w = IO.pipe
$stdout.reopen(w)
putc("é".dup.force_encoding("US-ASCII"))
putc(["é".dup.force_encoding("US-ASCII"), 1][0])
putc("é".b)
$stdout.flush
$stdout.reopen(old)
w.close
p r.read.bytes
