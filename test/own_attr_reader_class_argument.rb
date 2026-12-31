# A module's attr_reader that takes a class beside the name, as an argument or
# a parameter's default, keeps it and declares the attribute.
module Typed
  def attr_reader(name, type = String, *more)
    (@types ||= {})[name] = type
    super(name)
  end
  def types = @types
end
class Row
  extend Typed
  attr_reader :a
  attr_reader :b, Integer
  def initialize(a, b)
    @a = a
    @b = b
  end
end
r = Row.new("a", 2)
p r.a, r.b, Row.types

class Column
  def self.add(name, type)
    (@types ||= []) << type
    attr_reader name
  end
  def self.types = @types
  add :size, Float
  def initialize = @size = 4
end
p Column.new.size, Column.types
