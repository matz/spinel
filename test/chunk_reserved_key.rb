# Enumerable#chunk raises RuntimeError when the block answers a Symbol that
# begins with an underscore other than :_separator and :_alone, on every walk:
# the to_a of an Array or a Hash, and the Enumerator walked by each. A nil,
# Symbol or true/false key, or one a `next` gives, keeps chunk's meaning in
# the to_a.inspect of an Integer Array too, which walks the Array as the
# block grows it.

def reserved
  yield
rescue RuntimeError => e
  e.message
end

p(reserved { [1, 2, 3].chunk { |x| x == 3 ? :_ : :ok }.to_a })
p(reserved { { a: 1, b: 2 }.chunk { |k, v| v > 1 ? :_baz : k }.to_a })
p(reserved { [1, 2, 3].chunk { |x| x == 2 ? :_bar : x }.each { |r| p r } })
p(reserved { [1, 2, 3, 4].chunk { |x| next :_q if x == 2; x / 3 }.to_a.inspect })
p [1, 2].chunk { |x| :ok_ }.to_a
p(reserved { [1, 2].chunk { |x| :"_alone\0x" }.to_a })

p [1, 2, 3].chunk { |x| x.odd? ? :a : 1 }.to_a.inspect
p [1, 2, 3].chunk { |x| x.odd? }.to_a.inspect
p [1, 2, 3].chunk { |x| x.odd? ? nil : 1 }.to_a.inspect
p [1, 2, 3, 4].chunk { |x| next 5 if x == 2; x / 3 }.to_a.inspect
h = { 1 => 1, 2 => nil, 3 => 3, 4 => :_alone }
a = [1, 2, 3]
p a.chunk { |x| a << 3 << 4 if x == 1; h[x] }.to_a.inspect
b = [1, 2, 3]
p b.chunk { |x| b[1] = 9 if x == 2; x == 3 ? nil : x }.to_a.inspect
