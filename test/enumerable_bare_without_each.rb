# The call on self finds Enumerable's method. Its call to each is
# missing, and gets none of the arguments handed to the outer call.
class Basket
  include Enumerable
  def head
    first
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end

  def matches
    count((p :argument; [1].map { |x| x + 2 }.first))
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end

  def collect_items
    map { p :never }
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end

  def absent
    each
  rescue NameError => e
    p e.class, e.name
  end

  def nullable(a)
    count(a[4])
  rescue NoMethodError => e
    p e.name, e.args
  end

  def fold(op)
    reduce(op)
  rescue NoMethodError => e
    p e.name, e.args
  rescue TypeError => e
    p e.message
  end

  def empty_fold
    reduce
  rescue ArgumentError => e
    p e.message
  end

  def direct
    each(7)
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end
end
class Bag < Basket
end
bag = Bag.new
bag.head
bag.matches
bag.collect_items
bag.direct
bag.absent
bag.nullable([1])
bag.fold(:+)
bag.fold(3)

class Operator
  def to_str
    p :converted
    "+"
  end
end
bag.fold(Operator.new)
bag.empty_fold
begin
  bag.inject
rescue ArgumentError => e
  p e.message
end

class WithoutFold
  include Enumerable
  undef_method :reduce
  def run
    reduce()
  rescue NoMethodError => e
    p e.name
  end
end
WithoutFold.new.run

class Caller
  def raise(cls, msg)
    p :unexpected
  end
  def run
    Basket.new.reduce
  rescue ArgumentError => e
    p e.message
  end
end
Caller.new.run

# An inherited method sees the subclass's undef before it checks arity.
class NoCount < Basket
  undef_method :count
end
NoCount.new.matches
