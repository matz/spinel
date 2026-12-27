# Enumerator::Product walks its factors as it is read, and makes its size of
# theirs. All of it was laid out when the product was made: an endless factor
# raised, one that is no Enumerable was taken as empty, and the size was the
# number of tuples.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
class Sized < Bag
  def size = @a.size
end
class Plain; end

def show(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError => e
  puts "#{name}: #{e.class}: #{e.message}"
end

# endless factors
show("first") { Enumerator::Product.new((1..), [1, 2]).first(3) }
show("break") { r = nil; Enumerator::Product.new((1..), [1, 2]).each { |a, b| r = [a, b]; break if a > 1 }; r }
show("endless inside") { Enumerator::Product.new([:a], (1..)).first(2) }
show("lazy") { Enumerator::Product.new((1..), [3]).lazy.map { |a, b| a * b }.first(2) }
show("String Range") { Enumerator.product(("a"..), [1]).first(2) }
show("loop") { Enumerator.product(loop, [1]).size }

# each factor is walked when it is reached
show("order") do
  log = []
  a = Enumerator.new { |y| log << :a; y << 1; y << 2 }
  b = Enumerator.new { |y| log << :b; y << 3 }
  Enumerator::Product.new(a, b).each { |x| log << x }
  log
end
show("made, not walked") { log = []; Enumerator.product(Enumerator.new { |y| log << 1; y << 1 }); log }
show("raising") do
  log = []
  begin
    Enumerator.product(Enumerator.new { |y| y << 1; raise "stop" }, [2]).each { |a| log << a }
  rescue => e
    log << e.message
  end
  log
end
show("grown") { a = [1]; e = Enumerator.product(a, [5]); a << 2; e.to_a }

# the answer of each
show("each") { e = Enumerator::Product.new([1], [2]); e.each { }.equal?(e) }
show("each of none") { e = Enumerator::Product.new; [e.each { }.equal?(e), e.to_a, e.size] }

# a factor that is no Enumerable
show("Integer") { Enumerator.product(3).each { } }
show("nil") { Enumerator.product([1], nil).to_a }
show("object") { Enumerator.product([1], Plain.new).to_a }
show("not reached") { Enumerator.product([], Plain.new).to_a }

# sizes
show("size") { Enumerator.product([1, 2], 1..3, {a: 1}).size }
show("size, endless") { [Enumerator.product((1..), [1]).size, Enumerator.product([], (1..)).size, Enumerator.product((1..), []).size] }
show("size, unknown") { [Enumerator.product([1], Bag.new(1)).size, Enumerator.product(Bag.new(1), []).size, Enumerator.product(Enumerator.new { |y| y << 1 }).size] }
show("size, first of the two") { [Enumerator.product((1..), Bag.new(1)).size, Enumerator.product(Bag.new(1), (1..)).size] }
show("size, the program's") { [Enumerator.product(Sized.new(1, 2), [1, 2]).size, Enumerator.product(Plain.new).size] }

# as before
show("objects") { Enumerator.product(Bag.new(1, 2), Bag.new("A", "B")).to_a }
show("nested") { Enumerator.product(Enumerator.product([1], [2, 3]), [4]).to_a }
show("splat") { list = [[1, 2], [3]]; Enumerator.product(*list).map { |a, b| a + b } }
show("block") { r = []; Enumerator.product([1, 2], [3]) { |a, b| r << [a, b] }; r }

# with a block, product walks once and answers nil, or what a break gives
show("block's answer") do
  n = 0
  x = Enumerator.product(Enumerator.new { |y| n += 1; y << 1 }, [2]) { |a, b| a }
  [x, n]
end
show("block, break") { Enumerator.product((1..), [2]) { |a, b| break [a, b] if a > 2 } }
show("each's answer") { Enumerator::Product.new([1], [2]).each { }.class }
