# `def initialize(...); super; end` in a module mixed into a class whose
# chain reaches another module's initialize(attributes = {}), while an
# unrelated class includes a module by a constant the load record cannot
# resolve (`Mixed = [Plain].first`). Every module `super` then has a position
# the record cannot read, and an initialize's took the builtin slot model:
# one slot per positional argument of a `new`, none for its keywords, so
# `new(name: "alice")` handed nothing on and the parent raised a wrong
# count. The forward now takes the shape of the defs the record does reach.
module Plain; def plain = 1; end
Mixed = [Plain].first
class Other; include Mixed; end
module API
  def initialize(attributes = {})
    assign_attributes(attributes) if attributes
    super()
  end
  def assign_attributes(h) = h.each { |k, v| public_send("#{k}=", v) }
end
module Attributes
  module ClassMethods
    def _default_attributes = @defaults ||= { "name" => nil }
  end
  def self.included(base) = base.extend(ClassMethods)
  def initialize(...) # :nodoc:
    @attributes = self.class._default_attributes.dup
    super
  end
  def attributes = @attributes
end
class Person; end
class Person; include API
  end;
class Person; include Attributes
  end;
class Person
  attr_accessor :name, :age
end
pe = Person.new(name: "alice", age: 30)
p pe.name, pe.age, pe.attributes, Person.new.name
# the reached def takes keywords alone: the forward keeps the positional
# channel too (the unread position's def may take one), and an empty channel
# costs its taker nothing
module KW
  def initialize(k: 0) = (@k = k; super())
end
module Wrap
  def initialize(...)
    @w = :w
    super
  end
end
class Pos
  include KW
  include Wrap
  attr_reader :k, :w
end
p Pos.new(k: 3).k, Pos.new.w
