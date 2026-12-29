# Enumerable#to_set on a program's class, before and after the class gets a
# to_set of its own, loses the name, or gets another #each.
class Bag
  include Enumerable

  def initialize(*items) = @items = items

  def each
    @items.each { |x| yield x }
    self
  end
end

class Own < Bag; end
class Cut < Bag; end
class Walk < Bag; end
class Named < Bag
  def other = :other
end

class Hooked < Bag
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(*) = true
end

def pick(i) = [Bag.new(1, 2), Own.new(3, 4), Cut.new(5, 6), Walk.new(7, 8), Named.new(9), Hooked.new(10), [11]][i]
def set_of(v) = v.to_set
def size_of(v) = v.to_set.size
def nav(v) = v&.to_set
def doubled(v) = v.to_set { |x| x * 2 }

def answer
  yield
rescue NoMethodError => e
  e.message
end

OWN = Own.new(3, 4)
CUT = Cut.new(5)
WALK = Walk.new(7, 8)
def own_size = OWN.to_set.size
def cut_set = CUT.to_set
def walk_set = WALK.to_set

def show
  7.times { |i| p answer { set_of(pick(i)) } }
  p size_of(pick(1)), answer { nav(pick(2)) }, nav(nil), doubled(pick(3)), doubled(pick(0))
  p own_size, answer { cut_set }, walk_set
end

show

class Own
  def to_set = [1, 2, 3]
end
show

class Cut
  undef_method :to_set
end

class Hooked
  undef_method :to_set
end
show

class Walk
  def each = yield(70)
end

class Named
  alias to_set other
end
show

class Own
  remove_method :to_set
end
show
