# A module gives classes an attr_reader that takes a class, beside a base class
# whose macros print, store into a table of their own and compute a name.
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

class Base
  KIND = Float
  def self.fields = @fields ||= {}
  def self.field(name, type = String, default: nil, **opts)
    fields[name] = [type, default, opts]
    define_method(name) { instance_variable_get("@#{name}") || default }
    define_method("#{name}=") do |v|
      raise TypeError, "#{name}: #{type}" unless v.is_a?(type)
      instance_variable_set("@#{name}", v)
    end
  end
  def self.column(name, type = KIND)
    add(name, type)
  end
  def self.add(name, type = Integer, more = Symbol)
    (@columns ||= []) << [name, type, more]
    puts "#{name} #{type}"
    attr_reader name
  end
  def self.columns = @columns
end
class User < Base
  column :c
  column :d, Hash
  add :e
  def initialize = @c = 4
end
u = User.new
p u.c, User.columns
