# to_enum(:m) { size } on self returns an Enumerator whose size calls the
# block when asked (activesupport's Array#extract!, index_with): in a
# reopened Array, a top-level method and a program class, the block reading
# self, an ivar and the method's argument.
class Array
  def extract!
    return to_enum(:extract!) { size } unless block_given?
    extracted = []
    reject! { |e| yield(e) && extracted << e }
    extracted
  end
  def index_with(default = nil)
    return to_enum(:index_with) { size } unless block_given?
    each_with_object({}) { |e, h| h[e] = yield(e) }
  end
end
numbers = [1, 2, 3, 4]
e = numbers.extract!
p e.size
p e.each { |x| x.odd? }, numbers
p %i[a b].index_with.size
p %i[a b].index_with { |k| k.to_s }
def gen
  return enum_for(:gen) { 3 } unless block_given?
  yield 1; yield 2; yield 3
end
p gen.size, gen.to_a
class Box
  def initialize(a) = (@a = a)
  def first_n(n)
    return to_enum(:first_n, n) { [n, @a.size].min } unless block_given?
    @a.first(n).each { |x| yield x }
  end
end
b = Box.new([5, 6, 7])
e2 = b.first_n(2)
p e2.size, e2.to_a, b.first_n(9).size
arr = [1, 2]
e3 = arr.extract!
arr << 3
p e3.size
# a method named after the sized helper's prefix beside a sized one, and
# a parameter named as the size callback
class SzBag
  def sz_walk
    return to_enum(:sz_walk) unless block_given?
    yield :a
  end
  def walk
    return to_enum(:walk) { 2 } unless block_given?
    yield 1
    yield 2
  end
  def pwalk(__sz)
    return to_enum(:pwalk, __sz) { 3 } unless block_given?
    yield __sz
    yield __sz * 2
  end
end
sb = SzBag.new
p sb.sz_walk.to_a, sb.walk.to_a, sb.walk.size
p sb.pwalk(5).to_a, sb.pwalk(5).size
