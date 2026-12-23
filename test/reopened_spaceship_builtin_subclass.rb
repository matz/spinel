# A subclass of Array or Hash with no <=> of its own uses the program's
# reopened Array#<=> or Hash#<=>. Such a program failed to compile (sp_Array
# undeclared in the comparison dispatch), and sort/max on its instances
# raised NoMethodError from inside the method, which got self under the
# subclass's id rather than as the Array or Hash it embeds.
class Array; def <=>(o) = o.is_a?(Array) ? size <=> o.size : nil; end
class Bag < Array
  def initialize(*xs) = (super(); concat(xs))
end
class Deep < Bag; end
a = [Bag.new(1, 2, 3), 1].first
b = [Bag.new(9), 1].first
p Range.new(b, a), (Range.new(a, b) rescue $!.class)
p [Bag.new(1, 1), Bag.new(5), Bag.new(2, 2, 2)].sort, [Deep.new(1), Deep.new(1, 2)].max
p Range.new(b, a).cover?([7, 7]), Bag.new(1) <=> Bag.new(2, 3)
class Hash; def <=>(o) = o.is_a?(Hash) ? size <=> o.size : nil; end
class Opts < Hash; end
h1 = Opts.new; h1[:a] = 1
h2 = Opts.new; h2[:a] = 1; h2[:b] = 2
x = [h1, 1].first
y = [h2, 1].first
p Range.new(x, y), (Range.new(y, x) rescue $!.class)
