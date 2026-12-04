# An object of a BasicObject subclass that includes Kernel, given a
# singleton method, answers Kernel's methods, as it does without one.
class E < BasicObject
  include ::Kernel
end
e = E.new
def e.single = 1
p e.class, e.single, e.frozen?, e.is_a?(E), e.instance_of?(E), e.nil?
p e.respond_to?(:single), e.respond_to?(:nope)
p e.inspect.start_with?("#<E"), e.object_id.is_a?(Integer), e.hash.is_a?(Integer)
p e.dup.class, e.tap { |x| p x.class }.equal?(e)
f = E.new
p f.class, f.respond_to?(:single)

# a blank slate without Kernel answers none of them
class B < BasicObject
end
b = B.new
def b.single = 2
p b.single
begin
  b.class
rescue NoMethodError => ex
  puts ex.class
end

# and a SimpleDelegator with a singleton method
require "delegate"
s = SimpleDelegator.new("bob")
def s.extra = :x
p s.class, s.extra, s.upcase, s.is_a?(SimpleDelegator)
