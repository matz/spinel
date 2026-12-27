# A Method read out of an Array or a Hash and called with an Integer
# variable that holds nil: the target gets nil, not 0. `push` and `[]=` of an
# Integer Array store the nil, and a nil index is refused.
def maybe(f) = f ? 5 : nil
def show(x) = p(x)
def try
  yield
rescue TypeError, ArgumentError => e
  p e.class, e.message
end
none = maybe(false)
five = maybe(true)
ints = [1]
held = [ints.method(:push)]
held[0].call(none)
held[0].call(five)
held[0].call(7)
p ints
table = {store: ints.method(:[]=)}
table[:store].call(0, none)
p ints
try { table[:store].call(none, 9) }
p ints
table[:store].call(0, five)
p ints
at = [ints.method(:[])]
try { at[0].call(none) }
p at[0].call(maybe(true))
[method(:show)][0].call(none)
[method(:show)][0].call(five)
try { p [ints.method(:first)][0].call(none) }
