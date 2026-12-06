# A program's Numeric subclass (BigDecimal, `class Money < Numeric`) is a
# Numeric: boxed (read out of an Array or a Hash of mixed values) it answers
# is_a?(Numeric), `Numeric ===` and `when Numeric`, as a typed one answers
# is_a?. Active Model's NumericalityValidator checks a BigDecimal option
# this way. An Integer or Float is an instance of its own class, not of
# Numeric.
class Money < Numeric
  def initialize(v) = @v = v
end

class Cents < Money; end

opts = { amount: Money.new(1), count: 2 }
x = opts[:amount]
p x.is_a?(Numeric), x.kind_of?(Numeric), Numeric === x, x.is_a?(Comparable)

vals = [Money.new(1), Cents.new(2), 2, 2.5, "s", nil, :x, Rational(1, 3)]
k = [Numeric, Integer][ARGV.size]
vals.each do |v|
  r = case v
      when Integer then :int
      when Numeric then :num
      when String then :str
      else :other
      end
  p [v.is_a?(k), Numeric === v, v.instance_of?(Numeric), v.instance_of?(Money), r]
end

def num?(v) = v.is_a?(Numeric)
p num?(Cents.new(3)), num?("a")

m = Money.new(5)
p m.is_a?(Numeric), Numeric === m, m.instance_of?(Numeric)
p 2.instance_of?(Numeric), [2, "s"][0].instance_of?(Numeric)
