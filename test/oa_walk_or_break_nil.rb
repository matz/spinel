# A walk on an object array used as the left operand of `||` (or `&&`) has its
# value tested for truthiness, so discard propagation must stop there and keep
# the array boxed.
class Item
  attr_reader :v
  def initialize(v)
    @v = v
  end
end

def run_cases
  a = [Item.new(1), Item.new(2)]
  a.each { |x| break nil if x.v == 1 } || puts("fallback_nil")
  a.each { |x| break false if x.v == 1 } || puts("fallback_false")
  a.each { |x| x.v } || puts("never")
  a.each { |x| break nil if x.v == 1 } && puts("never_and")
  puts a.length
end

run_cases
