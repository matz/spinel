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

t = Step.new([5, 6, 7])
p t.find_index(5)
p t.current
p t.find_index(6)
p t.current
p t.find_index(9)
p t.current
p t.find_index { |x| x > 5 }
p t.current
p t.each_slice(1).first
p t.current
p t.each_slice(2).first(1)
p t.current
p t.each_cons(2).first
p t.current
p t.each_with_index.first
p t.current
p t.each_with_index.first(2)
p t.current
p t.each_slice(2).to_a
p t.each_cons(2).to_a
p t.each_with_index.to_a
p t.each_slice(2).map { |x| x.sum }
p t.each_with_index.map { |x, i| x * i }
p t.each_slice(2).size
p t.each_with_index.size
t.each_slice(2) { |x| p x }
t.each_with_index { |x, i| p [x, i] }

pr = Pairs.new
p pr.find_index([2, :b])
p pr.seen
p pr.each_slice(1).first
p pr.seen
p pr.each_with_index.first
p pr.seen
p pr.each_cons(2).to_a

f = Forever.new
p f.find_index(4)
p f.find_index { |x| x * x > 10 }
p f.each_slice(2).first(2)
p f.each_cons(3).first
p f.each_with_index.first(2)
