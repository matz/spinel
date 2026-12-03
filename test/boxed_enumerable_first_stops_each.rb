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
  def each(&blk)
    i = 0
    loop { blk.call(i += 1) }
  end
end

a = Step.new([5, 6, 7])
a = -1 if ARGV.size > 99
p a.first
p a.current
p a.lazy.map { |x| x * 10 }.first
p a.current
p a.lazy.map { |x| x * 10 }.first(2)
p a.current
p a.first(2)
p a.current
p a.take(1)
p a.current
p a.include?(5)
p a.current
p a.member?(6)
p a.current
p a.include?(9)
p a.current
p a.first(5)
p a.current

s = Step.new([1, 2, 3])
s = "s" if ARGV.size > 99
p s.first
p s.current

pr = Pairs.new
pr = 0 if ARGV.size > 99
p pr.first
p pr.seen
p pr.first(2)
p pr.seen
p pr.include?([1, :a])
p pr.seen

f = Forever.new
f = nil.to_a if ARGV.size > 99
p f.first
p f.first(3)
p f.take(2)
p f.include?(4)
p f.lazy.select(&:even?).first(2)

vals = [Step.new([8, 9]), [3, 4], 1..3]
vals.each do |v|
  p v.first
  p v.first(1)
end
p vals[0].current

e = Step.new([])
e = 1 if ARGV.size > 99
p e.first
p e.first(2)
p e.include?(1)

n = 5
n = Step.new([1]) if ARGV.size > 99
begin
  n.first
rescue NoMethodError => ex
  p ex.class
end
