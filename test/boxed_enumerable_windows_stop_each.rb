class Step
  include Enumerable
  attr_reader :current
  def initialize(src) = @src = src
  def each
    @src.each do |v|
      @current = v
      yield v
    end
  end
end

class Pairs
  include Enumerable
  attr_reader :seen
  def initialize = @seen = 0
  def each
    @seen += 1
    yield 1, :a
    @seen += 1
    yield 2, :b
    @seen += 1
    yield 3, :c
  end
end

class Forever
  include Enumerable
  def each
    i = 0
    loop { yield(i += 1) }
  end
end

b = Step.new([5, 6, 7])
b = -1 if ARGV.size > 99
p b.find_index(5)
p b.current
p b.find_index(6)
p b.current
p b.find_index(9)
p b.current
p b.each_slice(1).first
p b.current
p b.each_slice(2).first(1)
p b.current
p b.each_cons(2).first
p b.current
p b.each_with_index.first
p b.current
p b.each_with_index.first(2)
p b.current
p b.each_slice(2).to_a
p b.each_cons(2).to_a
p b.each_with_index.to_a

bp = Pairs.new
bp = "s" if ARGV.size > 99
p bp.find_index([1, :a])
p bp.seen
p bp.each_slice(2).first
p bp.seen
p bp.each_with_index.first
p bp.seen

bf = Forever.new
bf = 0 if ARGV.size > 99
p bf.find_index(4)
p bf.each_slice(2).first(2)
p bf.each_cons(3).first
p bf.each_with_index.first(2)

vals = [Step.new([8, 9]), [3, 4], 1..3]
vals.each do |v|
  p v.find_index(9)
  p v.each_slice(1).first
  p v.each_with_index.first
end
p vals[0].current
