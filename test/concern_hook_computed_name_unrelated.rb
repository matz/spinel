# Computed names on modules and classes no expanded hook touches: the calls
# run as usual, though the names are ones a Concern's hooks rely on.
module Concern
  def self.extended(base) = base.instance_variable_set(:@_dependencies, [])
  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
    end
  end
end

module Greeter
  extend Concern
  module ClassMethods
    def greet = :hi
  end
end

class Person
  include Greeter
end
p Person.greet

def call_on(object, name) = object.send(name)
def call_with(object, name, arg) = object.send(name, arg)

class Hooked
  def self.included = :own_included
  def self.extended = :own_extended
  def self.named = :own_named
end

module Plain
  def self.extended = :plain
end

p call_on(Hooked, "included"), call_on(Hooked, "extended"), call_on(Hooked, "named")
p call_on(Plain, :extended)
def either(o, a, b) = [o.public_send(a), o.__send__(b)]
p either(Hooked, "included", "extended")
p call_with(Class.new { def self.included(x) = [:mine, x] }, "included", 1)

other = Object.new
def set_on(object, name, value) = object.instance_variable_set(name, value)
set_on(other, "@_dependencies", [1])
p other.instance_variable_get(:@_dependencies)

