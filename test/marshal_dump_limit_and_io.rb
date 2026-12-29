# Marshal.dump's second and third argument: a depth limit, or what the dump is written to.
require "stringio"
def t
  yield
rescue => ex
  [ex.class, ex.message[0, 90]]
end
p t { Marshal.dump([1, [2]], 1) }, t { Marshal.dump([1, [2]], 2) }, t { Marshal.dump([1, [2]], 3) }, t { Marshal.dump(1, 0) }, t { Marshal.dump(1, 1) }
p t { Marshal.dump([1], -1) }, t { Marshal.dump([1], nil) }, t { Marshal.dump([1], "x") }
io = StringIO.new
r = Marshal.dump([1], io)
p r.equal?(io), io.string
p t { Marshal.dump([1], io, 5).class }, t { Marshal.dump([1], io, 1) }, t { Marshal.dump([1], 2, 3) }, t { Marshal.dump([1], nil, 5) }
p t { Marshal.dump({a: [1]}, 2) }, t { Marshal.dump({a: [1]}, 3) }, t { Marshal.dump("s", 0) }, t { Marshal.dump("s", 1) }, t { Marshal.dump([], 1) }, t { Marshal.dump(nil, 0) }
class W
  def write(s) = @s = s.dup
  def got = @s
end
w = W.new
p Marshal.dump({b: 2}, w).equal?(w), w.got
def any(o, t) = Marshal.dump(o, t)
p t { any([1], 1) }, t { any([1], w).got }, t { any([1], :no) }, t { any([[]], nil) }
r, wr = IO.pipe
Marshal.dump([7], wr, 5)
Marshal.dump("k", wr)
wr.close
p Marshal.load(r), Marshal.load(r)
