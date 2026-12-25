# Enumerator has an initialize_copy and an inspect of its own, but neither
# runs the block it holds: a super in a program's def of one of these names
# is a call of the name, as any other super is. When no method of the name
# defines, a class-body macro after a call that may run such a def (`h[n] = t`
# on a receiver the record does not know, which the runtime may call back
# from) is expanded.
module Macros
  def attribute(name, type)
    declare(name.to_s, type)
    define_method(name) { @attributes[name.to_s] }
    define_method("#{name}=") { |v| @attributes[name.to_s] = v }
  end
end
class Base
  extend Macros
  def self.types = @types ||= {}
  def self.declare(n, t)
    types[n] = t
  end
  def initialize = @attributes = {}
end
class User < Base
  attribute :name, :string
  attribute :age, :integer
end
class Box
  attr_reader :inner
  def initialize = @inner = +"x"
  def initialize_copy(other)
    super
    @inner = @inner.clone
  end
end
class Plain
  def inspect = super.sub(/0x\h+/, "0x")
end
u = User.new
u.name = "a"
u.age = 3
p [u.name, u.age]
p User.types
a = Box.new
b = a.dup
b.inner << "y"
p [a.inner, b.inner]
p Plain.new

# (what an Enumerator holds is not run by either)
ran = 0
e = Enumerator.new { |y| ran += 1; y << 1 }
e.dup
e.inspect
p ran
