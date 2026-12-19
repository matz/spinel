# A class that defines each but does not include Enumerable has none of
# Enumerable's methods: each call raises NoMethodError, as respond_to? says.
class Nums
  def initialize(*xs); @xs = xs; end
  def each; @xs.each { |x| yield x }; end
end
n = Nums.new(1, 2, 3)
p((n.find { |x| x > 1 } rescue $!.class))
p((n.map { |x| x } rescue $!.class))
p((n.select { |x| x > 1 } rescue $!.class))
p((n.include?(2) rescue $!.class))
p((n.to_a rescue $!.class))
p((n.first rescue $!.class))
p((n.find.class rescue $!.class))
p n.respond_to?(:find)
sum = 0
n.each { |x| sum += x }
p sum

# with Enumerable, by itself or a superclass, the methods answer
class ENums < Nums
  include Enumerable
end
class SubE < ENums; end
e = SubE.new(4, 5)
p e.map { |x| x * 2 }
p e.find { |x| x > 4 }
p e.include?(5)
