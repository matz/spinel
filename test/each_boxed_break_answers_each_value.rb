# each with a break in its block, on a receiver only known at run time:
# where no break is taken it answers what the each answers, the
# program's own each's value for an object of its class.
class Coll
  include Enumerable
  def initialize(*a) = @a = a
  def each
    return enum_for(:each) unless block_given?
    @a.each { |x| yield x }
    self
  end
  def inspect = "Coll#{@a}"
end
def b(x) = [x, 1][0]
p(b(Coll.new).each { |x| break [:brk, x] if x == 1; x })
p(b(Coll.new(2)).each { |x| break [:brk, x] if x == 1; x })
p(b(Coll.new(1)).each { |x| break [:brk, x] if x == 1; x })
p(b(Coll.new).each { |x| x })
class Odd
  def each
    yield 3
    :done
  end
end
p(b(Odd.new).each { |x| break 0 if x == 9 })
p(b(Odd.new).each { |x| break 0 if x == 3 })
p(b([1, 2]).each { |x| break 0 if x == 9 })
p(b({ a: 1 }).each { |k, v| break 0 if v == 9 })
p(b(Coll.new(4)).each.each { |x| break 0 if x == 9 })
