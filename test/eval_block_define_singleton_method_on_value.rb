# A define_singleton_method in an eval block of a class a variable holds is
# that class's alone. It has no place for one, so the call raises where it
# runs; it was filed under the code around the block, and the class went on
# with the inherited method. Under a class the program names it is defined.
class Base
  def self.tag = "base"
  def self.go = "#{tag}!"
end

class Named < Base; end
Named.instance_eval { define_singleton_method(:tag) { "named" }; 1 }
p Named.tag, Named.go, Base.go

def attempt
  yield
rescue NotImplementedError
  :raised
end

# (what CRuby answers, or the raise)
def one_of(got, want) = got == :raised || got == want

k = Class.new(Base)
p one_of(attempt { k.instance_eval { define_singleton_method(:tag) { "k" }; 1 }; k.go }, "k!")

l = Class.new(Base)
p one_of(attempt { l.class_eval { self.define_singleton_method(:tag) { "l" }; 1 }; l.go }, "l!")

made = [1, 2].map { |i| Class.new(Base) }
p one_of(attempt { made.each_with_index { |c, i| c.instance_eval { define_singleton_method(:tag) { "m" } if i > 0 } }; made[1].go }, "m!")

# one under a condition that does not hold raises nothing
n = Class.new(Base)
n.instance_eval { define_singleton_method(:tag) { "n" } if made.empty? }
p n.go

# nor does it answer a call at the top level
p respond_to?(:tag), Base.go
