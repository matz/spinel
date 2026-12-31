class Key
  attr_reader :calls
  def initialize = @calls = 0
  def hash
    @calls += 1
    1
  end
  def eql?(other) = true
end

keys = [Key.new, Key.new]
p [1, 2, 3, 4].uniq { |x| keys[x % 2] }, keys.map(&:calls)
p [1].uniq { raise "unexpected yield" }
p [].uniq { raise "unexpected yield" }
p [1, 2, 3].uniq { |x| break x }
p [[1, 2], [3, 0], [1, 4]].uniq { |a, b| a + b }
a = [1, 2, 3, 4]
def a.each = raise("unexpected each")
p a.uniq { |x| x % 2 }
p a.uniq! { |x| x % 2 }, a

[[1], 1..1, {a: 1}, [1].each, Struct.new(:a).new(1)].each do |items|
  count = 0
  p items.uniq { |x| count += 1; x }, count
end
begin
  [1].freeze.uniq! { raise "unexpected yield" }
rescue FrozenError => e
  p e.class
end

# a Range of objects with one element still calls the block
Step = Struct.new(:n) do
  include Comparable
  def <=>(other) = n <=> other.n
  def succ = Step.new(n + 1)
end
one = Step.new(1)
p((one..one).uniq { break :done })
count = 0
p (one..one).uniq { count += 1 }, count
