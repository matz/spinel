# A Method of minmax_by, take_while, drop_while, cycle and collect_concat, which
# an Array, a Hash, a Range, a Struct and an object take from Enumerable.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
end
S = Struct.new(:a, :b)
[Bag.new(3, 1, 2), [3, 1, 2], (1..3), S.new(5, 4)].each do |o|
  p o.method(:minmax_by).call { |x| -x }
  p o.method(:take_while).call { |x| x != 1 }
  p o.method(:drop_while).call { |x| x != 1 }
  p o.method(:collect_concat).call { |x| [x, x] }
  o.method(:cycle).call(2) { |x| print x, " " }
  puts
end
p Bag.new(3, 1).method(:minmax_by).call { |x| -x }
p [3, 1, 2].method(:minmax_by).call { |x| -x }
p({ a: 2, b: 1 }.method(:minmax_by).call { |k, v| v })
p({ a: 2, b: 1 }.method(:take_while).call { |k, v| v > 1 })
p({ a: 2, b: 1 }.method(:drop_while).call { |k, v| v > 1 })
p({ a: 2, b: 1 }.method(:collect_concat).call { |k, v| [k] * v })
m = [4, 8, 6].method(:minmax_by)
p m.arity, m.name, m.owner, [4, 8].method(:cycle).arity, [4, 8].method(:take_while).owner
by = ->(x) { x % 5 }
p m.call(&by), m.unbind.bind([7, 11]).call(&by)
p Bag.instance_method(:minmax_by).bind(Bag.new(9, 6)).call(&by)
p [[1, 2], [6, 3]].map(&:sum).method(:minmax_by).to_proc.call { |x| x }
begin
  [1].method(:minmax_bye)
rescue NameError => e
  puts e.class
end
