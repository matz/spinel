# String#scrub and scrub! with a block, written out or handed on as `&b`
# (a method's own, maybe none): the block answers the replacement of each
# invalid byte sequence; scrub! replaces in place and answers the String.

bad = "a\xffb\xfe".b.force_encoding("UTF-8")
p(bad.scrub { |x| "<#{x.unpack1("H*")}>" })
s = bad.dup
p(s.scrub! { |x| "?" })
p s
t = "ok".dup
p(t.scrub! { |x| "?" })

def sc(s, &b) = s.scrub(&b)
def sc_bang(s, &b) = s.scrub!(&b)
p sc(bad)
p(sc(bad) { |x| "[#{x.bytesize}]" })
u = bad.dup
p(sc_bang(u) { |x| "_" })
p u
v = bad.dup
p sc_bang(v)
p v
