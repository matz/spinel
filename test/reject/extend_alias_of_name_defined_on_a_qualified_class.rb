# Holder::Foo_Bar shares its last name with a top-level class, and defines a
# name only the run time knows on itself: the module's alias is not bound.
module Copies
  def orig = "module"
  alias_method :copied, :orig
end

class Foo_Bar
end

module Holder
  class Foo_Bar
    def self.orig = "own"
    extend Copies
    def self.make(name) = Foo_Bar.define_singleton_method(name) { "computed" }
  end
end

Holder::Foo_Bar.make(["cop", "ied"].join.to_sym)
p Holder::Foo_Bar.copied
