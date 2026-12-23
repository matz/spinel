# Freshly returned Arrays from String/Regexp/MatchData/Dir/caller/Array#dup
# accept heterogeneous element mutations (map!, []=, <<, push, unshift, insert,
# replace) just like Array literals, while frozen clones stay frozen and
# $LOAD_PATH keeps its object identity across in-place ops.
a = "a.b.c".split(".")
p a.map!(&:to_sym)
p a

b = "a b".split
b[0] = :first
b << 2
b.push(nil)
b.unshift(true)
b.insert(1, :ins)
p b

c = "x:y".partition(":")
c.replace([1, :two, "three"])
p c

d = "a\nb\n".lines
p d.map!(&:bytesize)

e = "a1b2".split(/\d/)
p e.map!(&:to_sym)

f = "abc".chars
p f.map!(&:to_sym)

g = "abc".bytes
p g.map!(&:to_s)

m = /(?<a>x)(?<b>y)/.match("xy")
n = m.names
p n.map!(&:to_sym)
off = m.offset(1)
off << :ok
p off

lp_id = $LOAD_PATH.object_id
$LOAD_PATH.reverse!
$LOAD_PATH.reverse!
p $LOAD_PATH.object_id == lp_id

lp_dup = $LOAD_PATH.dup
lp_dup << :sym
p lp_dup.last

c_arr = caller
c_arr[0] = :frame0
p c_arr[0]
