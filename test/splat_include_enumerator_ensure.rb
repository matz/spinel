# x.include?(*list) on a value of any class, where an Enumerator answers by a
# walk with an ensure: the walk is written once in each count's arm.
class Bag
  def include?(x) = x == 2 ? "yes" : false
end

class Deleg
  def initialize(t) = @t = t
  def include?(*a, &b) = @t.include?(*a, &b)
end

def list(n) = Array.new(n) { |i| i + 1 }

def each_two
  return to_enum(:each_two) unless block_given?
  yield 1
  yield 2
ensure
  $done = true
end

[Deleg.new(Bag.new), Bag.new, 1..3, [4, 5].each, each_two].each do |x|
  p x.include?(*list(1))
end
p $done
