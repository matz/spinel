# Method-body `include M` and `prepend M` in class methods of a fixed class
# take effect only when the method runs, guarded by link cells for method
# dispatch, super, presence queries (respond_to?, method_defined?), and
# ancestry queries (include?, is_a?, ===, ancestors).

# 1. Basic include before/after (previously test/reject/include_in_class_method.rb)
module Greet
  def hi(x) = x + 1
end
class Host
  def self.setup
    include Greet
  end
end
h = Host.new
p [h.respond_to?(:hi), Host.method_defined?(:hi), Host.include?(Greet), h.is_a?(Greet), Greet === h, Host.ancestors.take(2)]
begin
  h.hi(1)
rescue NoMethodError
  puts :before_raised
end
Host.setup
p [h.respond_to?(:hi), Host.method_defined?(:hi), Host.include?(Greet), h.is_a?(Greet), Greet === h, Host.ancestors.take(2)]
p h.hi(1)
Host.setup
p [h.hi(2), Host.ancestors.take(2)]

# 2. Prepend over own method with super
module Loud
  def speak = super.upcase
end
class Dog
  def speak = "woof"
  def self.make_loud!
    prepend Loud
  end
end
d = Dog.new
p [d.speak, Dog.include?(Loud), d.is_a?(Loud), Dog.ancestors.take(2)]
Dog.make_loud!
p [d.speak, Dog.include?(Loud), d.is_a?(Loud), Dog.ancestors.take(2)]

# 3. Include over superclass method with super
module Extra
  def val = [:extra, super]
end
class Parent
  def val = :parent
end
class Child < Parent
  def self.enable!
    include Extra
  end
end
c = Child.new
p [c.val, Child.include?(Extra), c.is_a?(Extra)]
Child.enable!
p [c.val, Child.include?(Extra), c.is_a?(Extra)]

# 4. Own method calling super into late-included module (before and after)
module BaseGreet
  def greet = "hello"
end
class OverrideHost
  def greet = super + "!"
  def self.setup
    include BaseGreet
  end
end
oh = OverrideHost.new
begin
  oh.greet
rescue NoMethodError
  puts :before_super_raised
end
OverrideHost.setup
p oh.greet

# 5. Conditional include inside class method + self.include / self.prepend
module Tag
  def tag = :tagged
end
module Bump
  def score = super + 5
end
class Box
  def score = 20
  def self.maybe(flag)
    self.include Tag if flag
  end
  def self.boost
    self.prepend Bump
  end
end
b = Box.new
Box.maybe(false)
p [b.respond_to?(:tag), Box.include?(Tag), b.score]
Box.maybe(true)
Box.boost
p [b.respond_to?(:tag), Box.include?(Tag), b.tag, b.score]

# 6. Multi-argument include (MRO order A before B)
module ModA
  def pick = :a
end
module ModB
  def pick = :b
  def b_only = :bo
end
class MultiHost
  def self.setup
    include ModA, ModB
  end
end
mh = MultiHost.new
p [mh.respond_to?(:pick), mh.respond_to?(:b_only)]
MultiHost.setup
p [mh.pick, mh.b_only, MultiHost.ancestors.take(3)]

# 7. Nested module include + module with ivar + class << self + namespaced class
module Inner
  def deep = :deep
end
module Outer
  include Inner
  def outer = @v * 2
end
module Ns
  class Worker
    def initialize(v) = @v = v
    class << self
      def enable
        include Outer
      end
    end
  end
end
w = Ns::Worker.new(21)
p [w.respond_to?(:deep), w.respond_to?(:outer), Ns::Worker.include?(Inner), w.is_a?(Inner)]
Ns::Worker.enable
p [w.respond_to?(:deep), w.respond_to?(:outer), w.deep, w.outer, Ns::Worker.include?(Inner), w.is_a?(Inner)]

# 8. Empty marker module ancestry
module Marker; end
class Marked
  def self.mark!
    include Marker
  end
end
mk = Marked.new
p [Marked.include?(Marker), mk.is_a?(Marker), Marked.ancestors.take(2)]
Marked.mark!
p [Marked.include?(Marker), mk.is_a?(Marker), Marked.ancestors.take(2)]
