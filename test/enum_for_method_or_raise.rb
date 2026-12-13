# `enum_for(__method__ || raise)`, as RBS and Steep write it (their checker
# reads __method__ as possibly nil): inside a method it names that method.
class Bag
  include Enumerable
  def initialize = @a = [1, 2, 3]
  def each_x(&b) = b ? @a.each(&b) : enum_for(__method__ || raise)
  def each(&b)
    return to_enum(__method__ || raise) unless b
    @a.each(&b)
    self
  end
  def each_pair_x
    return enum_for(__method__ || raise("no method")) unless block_given?
    @a.each_slice(2) { |s| yield s }
  end
  def each_from(base)
    return enum_for(__method__ || raise, base) unless block_given?
    @a.each { |x| yield base + x }
  end
end

b = Bag.new
p b.each_x.to_a
e = b.each_x
p e.next, e.next, e.next
b.each_x { |x| print x, " " }
puts
p b.each.to_a, b.map { |x| x * 10 }
p b.each.size
p b.each_pair_x.to_a
p b.each_from(100).to_a
p b.each_from(10).map { |x| x * 2 }
r = []
b.each_from(1) { |x| r << x }
p r
