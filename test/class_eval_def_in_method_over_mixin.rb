# A def of a name Enumerable or Comparable gives, made by class_eval in a
# method's body: until the method has run, the class and the ones below it
# answer the mixin's method.
class Bag
  include Enumerable

  def initialize(*items) = @items = items

  def each
    @items.each { |x| yield x }
    self
  end
end

class Sub < Bag; end
class Leaf < Sub; end
class Other < Bag; end

module Quick
  def count = :quick
end

class Fast < Bag
  prepend Quick
end

class Ver
  include Comparable
  attr_reader :n

  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end

def pick(i) = [Bag.new(1, 2), Sub.new(3, 4), Leaf.new(5, 6), Other.new(7, 8), [9, 10]][i]
def map_of(v) = v.map { |x| [x] }
def first_of(v) = v.first
def count_of(v) = v.count
def less(a, b) = a < b

def show
  5.times { |i| p [map_of(pick(i)), first_of(pick(i)), count_of(pick(i))] }
  p Sub.new(1).map { |x| x }, Leaf.new(2).first, Bag.new(3).first, count_of(Fast.new(1))
end

def redefine_sub
  Sub.class_eval do
    def map = [:late, yield(0)]
    def first = :late_first
  end
end

def redefine_all
  Bag.class_exec do
    def count = :late_count
  end
end

def redefine_ver
  Ver.class_eval do
    def <(other) = :less
  end
end

def never
  Other.class_eval do
    def first = :never
  end
end

show
redefine_sub
show
redefine_all
show
never if ARGV.size > 3
show

p less(Ver.new(1), Ver.new(2)), Ver.new(3) < Ver.new(2), less(1, 2)
redefine_ver
p less(Ver.new(1), Ver.new(2)), Ver.new(3) < Ver.new(2), less(1, 2)
