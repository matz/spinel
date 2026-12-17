# A Method of a Range of Strings or of Floats: the Range is a value (an
# sp_StrRange, an sp_FloatRange) the Method's self slot cannot carry, so
# its wrapper takes it boxed, as an Integer Range's. A String Range's
# Method read the pointer as the struct and crashed; a Float Range's did
# not compile, and its capture was no Method.
s = "a".."c"
p s.method(:min).call
p s.method(:first).call(2)
p s.method(:include?).call("b")
p s.method(:map).call(&:upcase)
p s.method(:min).owner
f = 1.5..3.5
m = f.method(:min)
p m.call
p m.receiver
p f.method(:include?).call(2.0)
p f.method(:max).call
p f.method(:max).owner
