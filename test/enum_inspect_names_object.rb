# A blockless call of Enumerable's on an object whose class defines each answers an Enumerator that inspects as the
# call on that object, `#<Enumerator: #<F>:find>`. It showed the Array the object's each yields.
class F
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return to_enum(:each) unless block_given?
    @a.each { |x| yield x }
  end
  def inspect = "#<F #{@a}>"
  def mine = [map, find, each_slice(2), each_with_object([]), min_by]
end

f = F.new(5, 6)
p f.find, f.detect, f.select, f.filter, f.reject, f.find_all, f.map, f.collect
p f.flat_map, f.collect_concat, f.filter_map, f.group_by, f.partition
p f.min_by, f.max_by, f.minmax_by, f.sort_by
p f.find_index, f.take_while, f.drop_while
p f.each_with_index, f.each_entry, f.reverse_each, f.each_slice(2), f.each_cons(2)
p f.each_with_object([1]), f.cycle, f.cycle(2), f.each, f.to_enum
p f.mine
p F.new(5, 6).find, F.new(1).map, F.new(1, 2, 3).each_slice(2)
puts F.new(5, 6).find.inspect
p f.map.with_index(1), f.map.each_with_index, f.map.each_slice(2), f.map.lazy

# the object is made once, and before the call's own argument
$n = 0
def make
  $n += 1
  F.new($n)
end
def width
  $n += 10
  2
end
p make.map, make.find, make.each_cons(2), make.each_slice(width), $n
def pick(f) = f ? F.new(7) : nil
p pick(true)&.map, pick(false)&.map
p({ a: make.select, b: [make.partition] })
def early
  return make.find if $n > 0
  nil
end
p early

# a memo shows what the walk has put into it
e = make.each_with_object([:z])
p e
e.each { |v, m| m << v }
p e

# a class with a size of its own, and one whose each answers nothing without a block
class L
  include Enumerable
  def initialize(n) = @n = n
  def each
    @n.times { |i| yield i }
  end
  def size = @n
  def inspect = "L(#{@n})"
  def up = L.new(@n + 1)
end
l = L.new(2)
p l.up.find, l.up.map, l.up.each_slice(2), l.up.each_cons(2), l.up.each_slice(2).size, l.up.map.size
p l.up.each_slice(2).to_a, l.map.with_index { |v, i| [v, i] }

S = Struct.new(:a, :b)
s = S.new(1, 2)
p s.map, s.find, S.new(3, 4).map, S.new(3, 4).group_by, s.each_slice(2)

# an Array still shows itself
p [1, 2].map, [1, 2].find, [1, 2].each_slice(2)
