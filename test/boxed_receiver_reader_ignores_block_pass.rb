# A reader that leaves a block unused (first, last, take, values_at, dig)
# called with `&b` on a receiver that may hold an Array or an object of the
# program's: the Array answers as the call without the block, the object
# runs its own method or raises NoMethodError, with or without a block
# given, and through a delegator's method_missing that forwards both.

class U
  def name = 9
end

def f(x, &b) = x.first(&b)
def g(x, n, &b) = x.first(n, &b)
def h(x, *a, &b) = x.take(*a, &b)
p f([3, 1, 2])
p f([3, 1, 2]) { }
p g([3, 1, 2], 2)
p g([3, 1, 2], 2) { }
p h([3, 1, 2], 2)
begin
  f(U.new)
rescue NoMethodError => e
  puts e.message
end

class V
  def first(n = 1) = "V#{n}"
end

def k(x, &b) = x.first(&b)
p k(V.new)
p k([5, 6]) { }
p k(V.new) { }

class Delegator < BasicObject
  def initialize(obj)
    __setobj__(obj)
  end

  def method_missing(m, *args, &block)
    target = __getobj__
    if target.respond_to?(m)
      target.__send__(m, *args, &block)
    else
      ::Kernel.raise ::NoMethodError, "undefined method '#{m}'"
    end
  end
end

class SimpleDelegator < Delegator
  def __getobj__ = @delegate_sd_obj
  def __setobj__(obj)
    @delegate_sd_obj = obj
  end
end

class User
  def initialize(n) = @n = n
  def name = @n
end

u = SimpleDelegator.new(User.new("tom"))
a = SimpleDelegator.new([3, 1, 2])
puts u.name
p a.first
p a.first(2)
p a.last { }
p a.values_at(0, 2)
a.each { |x| print x }
puts
p a.size
begin
  u.first
rescue NoMethodError => e
  puts e.message
end
