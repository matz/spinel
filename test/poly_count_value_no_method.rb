# count(v) on a boxed object counts an Enumerable's items, and raises
# NoMethodError where the object's class has no count and no Enumerable
class Base
  def run(n, a) = public_send(n, a) { |x| x }
end
class Sub < Base
  def count(t = 0) = [:own, t]
end
class Walks
  include Enumerable
  def each
    yield 2
    yield [2, 3]
    yield 2
  end
end
class Lists
  def to_a = [2]
end
Pair = Struct.new(:a, :b)

p Sub.new.run("count", 2)
begin
  p Base.new.run("count", 2)
rescue NoMethodError => e
  puts e.message
end
[[1, 2, 2], { 1 => 2 }, (1..3), Sub.new, Base.new, Walks.new, Lists.new, Pair.new(2, 2)].each do |o|
  begin
    p o.count(print("v ").then { 2 })
  rescue NoMethodError => e
    puts e.message
  end
end
p [Walks.new, 1][0].count([2, 3])
