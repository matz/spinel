# A method_missing on a base class that no code builds, calling a method
# only its subclasses define (delegate.rb's Delegator#__getobj__), while it
# forwards its block with __send__: the base has no object of its own, so
# the bare call is not sent back into method_missing.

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
  def __getobj__
    @delegate_sd_obj
  end

  def __setobj__(obj)
    @delegate_sd_obj = obj
  end
end

class User
  def initialize(n) = @n = n
  def name = @n
end

puts SimpleDelegator.new(User.new("tom")).name
puts SimpleDelegator.new([3, 1, 2]).size
d = SimpleDelegator.new([3, 1, 2])
begin
  d.no_such_method
rescue NoMethodError => e
  puts e.message
end

# The same shape where the base is built too: its own objects reach the
# subclass method through method_missing's arm.
class Base
  def method_missing(m, *args, &block)
    m == :value ? 42 : super
  end

  def show
    value
  end
end

class Leaf < Base
  def value = 7
end

p Leaf.new.show
p Base.new.show
