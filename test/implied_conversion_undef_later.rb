# An implied conversion after an undef or a removal of its method finds
# none: to_ary leaves the object whole, to_proc and to_hash raise CRuby's
# TypeError, and a for loop's each raises NoMethodError. A method_missing
# that calls super finds none either: its NoMethodError is the conversion's
# own answer for none. A to_ary that answers no Array is a TypeError. An
# undef in a class body inside a lambda counts once the lambda has run.
class Pair
  def to_ary = [1, 2]
end
class Dbl
  def to_proc = proc { |x| x * 10 }
end
class Opts
  def to_hash = {a: 1}
end
class Bag
  def each
    yield 1
    yield 2
  end
end
class Ghost
  def method_missing(n, *a) = super
end
class Bad
end

# (one class per method: each operand has its class's type)
def split(o)
  a, b = o
  [a.class, b]
end
def split_ghost(o)
  a, b = o
  [a.class, b]
end
def split_bad(o)
  a, b = o
  [a.class, b]
rescue TypeError => e
  e.message
end
def doubled(f)
  [1, 2].map(&f)
rescue TypeError => e
  e.message
end
def doubled_ghost(f)
  [1, 2].map(&f)
rescue TypeError => e
  e.message
end
def kw(**k) = k
def spread(o)
  kw(**o)
rescue TypeError => e
  e.message
end
def looped(o)
  r = []
  for x in o
    r << x
  end
  r
rescue NoMethodError => e
  e.class
end

def run_all(label)
  p [label, split(Pair.new), doubled(Dbl.new), spread(Opts.new), looped(Bag.new)]
  p [label, split_ghost(Ghost.new), doubled_ghost(Ghost.new)]
  p [label, split_bad(Bad.new)]
end

run_all(:before)
class Pair
  undef to_ary
end
class Dbl
  undef to_proc
end
class Opts
  remove_method :to_hash
end
class Bag
  undef each
end
class Ghost
  def to_ary = [3, 4]
  def to_proc = proc { |x| x + 1 }
end
class Bad
  def to_ary = 5
end
run_all(:after)

class Slot
  def to_ary = [5, 6]
end
class Table
  def to_hash = {b: 2}
end
drop = -> {
  class Slot
    undef_method :to_ary
  end
  class Table
    undef_method :to_hash
  end
  nil
}
drop.call
a, b = Slot.new
p [:lambda, a.class, b]
begin
  p kw(**Table.new)
rescue TypeError => e
  p [:lambda, e.message]
end
