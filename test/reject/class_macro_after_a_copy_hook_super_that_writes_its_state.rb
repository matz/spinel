# A super in initialize_copy still does what the next method of the name does:
# the macro after `declare`, which runs B#initialize_copy and through it
# A#initialize_copy, reads the state that one writes, refused.
module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{@sfx}") { name.to_s }
  end
end
class A
  def initialize_copy(other)
    Base.instance_variable_set(:@sfx, "b")
    "A"
  end
end
class B < A
  def initialize_copy(other)
    super
  end
end
class Base
  extend Macros
  @sfx = "a"
  def self.declare(n) = B.new.dup
  attribute :title
  attribute :body
end
p Base.instance_methods(false).sort
