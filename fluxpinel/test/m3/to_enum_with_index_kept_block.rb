# a method keeps the block that with_index gives it, and calls it later
class Keeper
  attr_reader :kept
  def initialize(a) = @a = a
  def walk(&b)
    @kept = b
    @a.each { |x| b.call(x) }
    self
  end
end

def churn(n) = n == 0 ? 0 : [n, n.to_s * 3].size + churn(n - 1)

def collect(k, from)
  seen = []
  k.to_enum(:walk).with_index(from) { |x, i| seen << [x, i] }
  seen
end

k = Keeper.new([1, 2])
seen = collect(k, 10)
p seen
churn(200)
GC.start
k.kept.call(3)
churn(200)
k.kept.call(4)
p seen

k2 = Keeper.new(["a"])
total = 0
k2.to_enum(:walk).each_with_index { |x, i| total += i + x.size }
k2.kept.call("bcd")
p total

# the jumps of the block, while the method runs
p Keeper.new([1, 2, 3]).to_enum(:walk).with_index { |x, i| break x * 10 if i == 1 }
p Keeper.new([1, 2]).to_enum(:walk).with_index { |x, i| next i; }.class
def first_of(k) = k.to_enum(:walk).with_index { |x, i| return [x, i] }
p first_of(Keeper.new([7, 8]))
begin
  Keeper.new([1]).to_enum(:walk).with_index { |x, i| raise ArgumentError, "at #{i}" }
rescue ArgumentError => e
  p e.message
end

# one with_index inside another
a = Keeper.new([1, 2])
b = Keeper.new([3])
out = []
a.to_enum(:walk).with_index { |x, i| b.to_enum(:walk).with_index(5) { |y, j| out << [x, i, y, j] } }
b.kept.call(9)
p out
