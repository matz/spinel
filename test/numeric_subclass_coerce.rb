# Numeric#coerce, #-@ and #clone(freeze:) for a subclass that defines none of them
class Meters < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def to_f = @v.to_f
  def ==(other) = other.is_a?(Meters) && @v == other.v
  def inspect = "Meters(#{@v})"
end
class Pairs < Meters
  def coerce(other) = [Pairs.new(other), self]
  def -(other) = Pairs.new(@v - other.v)
  def inspect = "Pairs(#{@v})"
end
class Bare < Numeric; end
class Text < Numeric
  def coerce(other) = "no pair"
end
class Outer < Meters
  def coerce(other) = [:outer, super]
  def -@ = [:minus, super]
end

def try
  p yield
rescue NoMethodError, TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

m = Meters.new(3)
try { m.coerce(2) }
try { m.coerce(2.5) }
try { m.coerce(1r) }
try { m.coerce("1.5") }
try { m.coerce(Meters.new(4)) }
try { m.coerce(nil) }
try { Bare.new.coerce(nil) }
try { Bare.new.coerce(1) }
try { m.send(:coerce, 1) }
try { m.method(:coerce).call(1) }
try { [m.respond_to?(:coerce), m.respond_to?(:-@)] }

# the operators of Integer, Float and Rational ask it
try { [3 + m, 3 - m, 1.5 * m, 6 / m, 1r + m, 2**70 * m] }
try { [1 < m, 5 <=> m, 3.0 >= m] }
try { 7.fdiv(m) }
try { [m, 2, 3.5].sum }
try { 1 + Bare.new }
try { 1 + Text.new }

try { -m }
try { -Pairs.new(3) }
try { -Bare.new }
try { -Text.new }
try { [m, Pairs.new(4)].map(&:-@) }
try { -Outer.new(2) }
try { Outer.new(2).coerce(1) }

# boxed beside the numbers, which keep their own
[1, -1.5, 1r, 2**70, 2i, m, nil, "s"].each do |x|
  try { x.coerce(2) }
  try { x.coerce(*[2.5]) }
  try { -x }
end

try { m.clone.equal?(m) }
try { m.clone(freeze: true).equal?(m) }
try { m.clone(freeze: nil).equal?(m) }
try { m.clone(freeze: false) }
try { m.clone(freeze: 1) }
try { m.dup.equal?(m) }
try { [m.eql?(Meters.new(3)), m.eql?(Meters.new(4)), m.eql?(3)] }
