# spinel: int64
# Struct#[], #[]= and #dig convert a key that is no member name as an
# Integer offset: nil, true or an Array is the TypeError (dig too), an
# offset out of range is IndexError and an unknown name NameError for
# #[], nil for #dig. Both the typed and the boxed receiver.
S = Struct.new(:x, :y)
def id(x) = x
id(1); id("s"); id(nil)

def show
  p yield
rescue => e
  p [e.class, e.message]
end

[nil, 1.5, -1, 2, -3, :x, :z, "y", "w", true, [1], 1..2, 3.0e9].each do |k|
  show { id(S.new(1, 2))[id(k)] }
  show { id(S.new(1, 2)).dig(id(k)) }
  show { x = id(S.new(1, 2)).dup; x[id(k)] = 9; x.to_a }
end

s = S.new(1, 2)
show { s[nil] }
show { s.dig(nil) }
show { s[nil] = 3 }
show { s[true] }
show { s[2] }
show { s[-3] = 0 }
show { s.dig(5) }
show { s.dig(:z) }
show { s.dig(1.9) }
show { s[[1]] }
show { s[Float::NAN] }
show { s["w"] = 1 }
