# A keyword_init Struct given one positional Hash takes its pairs as the
# keywords, as CRuby's Struct#initialize does; more arguments, or a key
# naming no member, are still the ArgumentError.
K = Struct.new(:a, :b, keyword_init: true)
def id(x) = x

def show
  p yield
rescue ArgumentError => e
  p [e.class, e.message]
end

show { K.new({a: 1}).to_a }
h = {b: 2}
show { K.new(h).to_a }
show { K.new(id({a: 3, b: 4})).to_a }
show { K.new({}).to_a }
show { K.new({c: 1}) }
show { K.new({a: 1}, b: 2) }
show { K.new(1) }
show { K.new(a: 5).to_a }

class K2 < K; end
show { K2.new({b: 6}).to_a }
