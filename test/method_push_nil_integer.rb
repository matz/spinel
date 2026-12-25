# A Method of an Integer Array called with a value that may be nil:
# `push` and `[]=` store the nil, as the plain calls do.
def maybe(f) = f ? 5 : nil
def try
  yield
rescue TypeError => e
  p e.class, e.message
end
none = maybe(false)
five = maybe(true)
ints = [1]
push = ints.method(:push)
p push.call(none)
push.call(five)
push.call(none, 2)
push.call(*[3, none])
push.call(nil)
p ints
set = ints.method(:[]=)
p set.call(0, none)
p set.call(2, five)
p set.call(1, nil)
p ints
at = ints.method(:[])
p set.call(0, at.call(3))
p set.call(1, at.call(0))
p ints
try { set.call(none, 1) }
strs = ["a"]
try { strs.method(:[]=).call(none, "b") }
p strs
ints.freeze
begin
  push.call(none)
rescue FrozenError => e
  p e.class
end
