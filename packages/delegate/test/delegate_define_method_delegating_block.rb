# define_method with Delegator.delegating_block: the method forwards to the
# delegate object, as DelegateClass builds its methods.
require "delegate"

class Sized < SimpleDelegator
  define_method(:sz, Delegator.delegating_block(:size))
end

class Wrap < SimpleDelegator
  [:size, :first, :each, :map].each do |m|
    define_method(m, Delegator.delegating_block(m))
  end
end

p Sized.new([1, 2, 3]).sz
w = Wrap.new([4, 5, 6])
p w.size, w.first, w.first(2)
w.each { |x| print x, "," }
puts
p w.map { |x| x + 1 }
p Wrap.instance_method(:first).arity
