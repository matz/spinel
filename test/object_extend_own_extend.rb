# An `extend` the program gives a class by an alias, a define_method or a module is called on a new object
module Extra
  def extra = 1
end

class Aliased
  def custom(mod) = 123
  alias extend custom
end
p Aliased.new.extend(Extra)
a = Aliased.new.extend(Extra)
p a

class Base
  def custom(mod) = [mod, 2]
  alias_method :extend, :custom
end
class Derived < Base; end
p Derived.new.extend(Extra)

class Defined
  define_method(:extend) { |mod| mod.name }
end
p Defined.new.extend(Extra)

module Own
  def extend(mod) = :own
end
class Including
  include Own
end
p Including.new.extend(Extra)

module Hooked
  def self.extended(obj) = puts("hook")
end
class Parent
  def extend(mod) = :inherited
end
class Child < Parent; end
p Child.new.extend(Hooked)
