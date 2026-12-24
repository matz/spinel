# spinel: int64
# A number divided by an object with #coerce, by the named methods: Integer
# asks the coerced pair for the method itself, Float and Rational build theirs
# over `/` and `floor`, as Numeric does.
class Amount
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other) = [Amount.new(other), self]
  def inspect = "Amount(#{v})"
  def /(o) = Amount.new(v / (o.is_a?(Amount) ? o.v : o))
  def *(o) = Amount.new(v * (o.is_a?(Amount) ? o.v : o))
  def -(o) = Amount.new(v - (o.is_a?(Amount) ? o.v : o))
  def **(o) = Amount.new(v ** o.v)
  def div(o) = v.div(o.v)
  def divmod(o) = [v.div(o.v), Amount.new(v % o.v)]
  def fdiv(o) = v.fdiv(o.v)
  def floor = v.floor
  def ==(o) = v == (o.is_a?(Amount) ? o.v : o)
end

# (the idiom that answers two plain numbers)
class Plain
  def coerce(other) = [other.to_f, 2.0]
end

class Bare
  def coerce(other) = [Bare.new, self]
end

def try
  yield
rescue NoMethodError, ZeroDivisionError => e
  "#{e.class}: #{e.message}"
end

a = Amount.new(2)
p 7.divmod(a), 7.div(a), 7.fdiv(a), 7.quo(a), 7.pow(a)
p 7.5.divmod(a), 7.5.div(a), 7.5.fdiv(a), 7.5.quo(a)
p 7r.divmod(a), 7r.div(a), 7r.quo(a)
p (2**70).div(a), (2**70).quo(a)
p 7r == Amount.new(7), 7r != Amount.new(7), 7r === Amount.new(7), 7r == Amount.new(8), 7r == Plain.new, 7r != "a"

# a boxed number, a boxed object
[7, 7.5, 7r].each { |n| p n.divmod(a), n.div(a), n.quo(a) }
x = [a, "a"][0]
p 7.divmod(x), 7.div(x), 7.fdiv(x), 7.quo(x), 7.5.div(x), 7r.divmod(x)

b = Plain.new
p 7.divmod(b), 7.div(b), 7.fdiv(b), 7.quo(b), 7.0.divmod(b), 7.0.div(b), 7r.div(b), 7r.fdiv(b)

c = Bare.new
puts try { 7.divmod(c) }, try { 7.div(c) }, try { 7.0.div(c) }, try { 7r.quo(c) }
puts try { 7.0.div(Amount.new(0)) }, try { 7r.div(Amount.new(0)) }
