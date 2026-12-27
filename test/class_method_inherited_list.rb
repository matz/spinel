# A class method that a class below inherits, or a method of Module, which
# lists or asks for the instance methods of the class it runs on.
class Base
  def self.own = instance_methods(false).sort
  def self.has(n) = method_defined?(n)
  def self.has_extra = method_defined?(:extra)
  def base = 0
end
class Under < Base
  def extra = 1
end
p Base.own
p Base.subclasses.map { |k| [k.own, k.has(:extra), k.has_extra] }
p Base.has(:extra), Base.has_extra

# The list before and after a later def, beside a query of the name.
class Module
  def mine = instance_methods(false).sort
  def ask(n) = [method_defined?(n), protected_method_defined?(n)]
end
class Grows
  def one = 1
end
class Child < Grows
  def two = 2
end
p Grows.mine, Child.mine, Grows.ask(:late), Child.ask(:late), Grows.ask(:two)
class Grows
  def late = 3
  attr_reader :read
end
p Grows.mine, Child.mine, Grows.ask(:late), Child.ask(:late)

module Lists
  def listed = instance_methods(false).sort
end
class Host
  extend Lists
  def first = 1
end
p Host.listed
class Host
  def second = 2
end
p Host.listed

# A class method of the name is the program's.
class Named
  def self.instance_methods(all = true) = [:named, all]
  def self.show = instance_methods(false)
end
class NamedBelow < Named; end
p Named.show, NamedBelow.show

# An accessor that a class declares again is its own too.
class Above
  attr_accessor :value
end
class Again < Above
  attr_accessor :value
end
class Plain < Above; end
p Again.instance_methods(false).sort, Plain.instance_methods(false), Again.method_defined?(:value, false)
