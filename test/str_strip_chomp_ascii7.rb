# spinel: gc-stress
# strip / chomp / chop / delete_prefix / delete_suffix propagate the
# ASCII7 cache flag like lstrip / rstrip / substr already do, so a
# following length / ascii_only? / case conversion does not rescan.
# Non-ASCII results must still report their real character counts.
def show(s)
  p [s, s.length, s.bytesize, s.ascii_only?, s.upcase]
end

show("  hello  ".strip)
show("\t\nabc\r\n".strip)
show("   ".strip)
show("".strip)
show("  héllo  ".strip)
show("  日本語  ".strip)
show("hello\n".chomp)
show("hello\r\n".chomp)
show("hello\r".chomp)
show("hello".chomp)
show("\n".chomp)
show("héllo\n".chomp)
show("hello!!".chomp("!"))
show("hello\n\n".chomp(""))
show("hello".chomp(nil))
show("hello".chop)
show("hello\r\n".chop)
show("a".chop)
show("".chop)
show("héllo".chop)
show("héllö".chop)
show("PREhello".delete_prefix("PRE"))
show("hello".delete_prefix("PRE"))
show("PRE".delete_prefix("PRE"))
show("".delete_prefix("PRE"))
show("préhello".delete_prefix("pré"))
show("helloSUF".delete_suffix("SUF"))
show("hello".delete_suffix("SUF"))
show("SUF".delete_suffix("SUF"))
show("hellö".delete_suffix("ö"))
show("  abc  ".strip.delete_prefix("a").delete_suffix("c"))
show("line\n".chomp.chop)
show("  abc  ".b.strip)
show("abc\n".b.chomp)

# A propagated flag must not survive a later mutation to non-ASCII.
s = "  abc  ".strip
s << "é"
p [s, s.length, s.ascii_only?]
t = "abc\n".chomp
t.setbyte(0, 0xC3)
p [t.bytesize, t.ascii_only?]
u = "PREabc".delete_prefix("PRE")
u << "é"
p [u, u.length, u.ascii_only?, u.upcase]

# High-byte binary results must not be marked ASCII7.
show("  \xFF  ".b.strip)
show("\xFF\n".b.chomp)
show("\xFF!".b.chop)
show("PRE\xFF".b.delete_prefix("PRE"))
show("\xFFSUF".b.delete_suffix("SUF"))

# Non-ASCII kept in the result on the copy / no-strip paths.
show("héllo".chomp(nil))
show("héllo".chomp(""))
show("héllo".chomp("x"))
show("héllo".delete_prefix("x"))
show("héllo".delete_suffix("x"))

long = "  " + ("a" * 5000) + "  "
p [long.strip.length, long.strip.ascii_only?, long.strip.upcase.length]
p [("é" * 100).strip.length, ("é" * 100).strip.ascii_only?]
