# A splat of a boxed object and a boxed call with a block run the method
# that stands when they run, not the last one the program defines.
class Pair
  def initialize(a, b)
    @a = a
    @b = b
  end

  def to_a = [@a, @b]

  def walk
    yield @a
    :first
  end

  def twice(n = 2, &blk)
    n.times { |i| blk.call(i) }
    self.class
  end

  def self.make
    yield new(1, 2)
  end
end

class Triple < Pair
end

class Bag
  def to_a = [:bag]

  def walk
    return :none unless block_given?
    yield 10
  end
end

def pick(i) = [Pair.new(1, "x"), Triple.new(3, nil), Bag.new, 5, nil, [6, 7]][i]
def gather(*r) = r

def spread = (0..5).map { |i| x = pick(i); [*x] }
def walk(i) = pick(i).walk { |x| x.inspect }

one = pick(0)
bag = pick(2)
p spread, gather(0, *one, 9)
p walk(0), walk(1), walk(2)
p(one.walk { |x| break x + 100 })
p(bag.walk { |x| next x + 1 })
p(one.twice { |i| p i })
kept = proc { |x| [:kept, x] }
p bag.walk(&kept), bag.walk(&:succ)
p(Pair.make { |q| q.to_a })

class Pair
  def to_a = [@b, @a, :two]

  def walk
    yield @a
    yield @b
    [:second]
  end

  def twice(n = 1, &blk)
    blk.call(:once)
    n
  end

  def self.make
    [yield(new(3, 4)), :made]
  end
end

p spread, gather(0, *one, 9)
p walk(0), walk(1), walk(2)
p(one.walk { |x| break x.to_s * 2 if x == "x" })
p(one.twice { |i| p i })
p(Pair.make { |q| q.to_a })

class Bag
  def to_a = ["sack", 2.5]

  def walk
    [yield("s"), yield(nil)]
  end
end

class Triple
  def to_a = nil
end

p [*bag], [*pick(1)].size, [*one]
p walk(2)
p(bag.walk { |x| next :nil unless x; x })
p bag.walk(&kept)
