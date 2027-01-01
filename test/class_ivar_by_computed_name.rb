# instance_variable_get, _set and _defined? with a name the run gives, on a class from its own methods
class Config
  @level = 1
  class << self
    attr_writer :port
    attr_accessor :host
    def [](key) = instance_variable_get("@#{key}")
    def []=(key, value)
      instance_variable_set("@#{key}", value)
    end
    def set?(key) = instance_variable_defined?(:"@#{key}")
    def level = @level
    def dump(*keys) = keys.to_h { |k| [k, instance_variable_get("@#{k}")] }
    def fill(values) = values.each { |k, v| instance_variable_set("@#{k}", v) }
  end
end
Config.port = 8080
Config.host = "h"
p Config[:port], Config["host"], Config[:level], Config[:none]
p Config.set?(:port), Config.set?(:none), Config.set?(:level)
Config[:level] = "two"
p Config.level, Config[:level]
Config.fill(host: nil, extra: [1])
p Config.dump(:host, :extra, :port), Config.set?(:extra)

# Each class has its own variables, also of a name no class body writes
class Base
  @a = 1
  def self.has?(name) = instance_variable_defined?(name)
  def self.read(name) = instance_variable_get(name)
  def self.memo(key)
    name = "@memo_#{key}"
    return instance_variable_get(name) if instance_variable_defined?(name)
    instance_variable_set(name, yield)
  end
end
class Derived < Base
  @b = 2
end
p Base.has?(:@a), Base.has?(:@b), Derived.has?(:@a), Derived.has?(:@b)
p Base.read("@a"), Base.read("@b"), Derived.read(:@a), Derived.read(:@b)
p Base.memo(:x) { 5 }, Base.memo(:x) { 6 }, Derived.memo(:x) { "d" }, Derived.memo(:x) { 7 }

# A module's method on the classes that extend it
module Attrs
  def attr_value(key) = instance_variable_get(:"@#{key}")
end
class First
  extend Attrs
  @x = [1]
end
class Second
  extend Attrs
  @y = :s
end
p First.attr_value(:x), Second.attr_value(:x), Second.attr_value(:y)

# A name that is no instance variable's
begin
  Base.read("a")
rescue NameError => e
  p e.message
end
begin
  Base.read(3)
rescue TypeError => e
  p e.message
end

# A class without variables of its own still checks the name
class Empty
  def self.read(name) = instance_variable_get(name)
end
p Empty.read(:@none)
begin
  Empty.read(nil)
rescue TypeError => e
  p e.message
end

# An object that to_str makes a name
class VarName
  def to_str = "@a"
end
p Base.read(VarName.new), Base.has?(VarName.new)

# One whose to_str gives no String
class BadName
  def initialize(value) = @value = value
  def to_str = @value
end
p Base.read(BadName.new("@a"))
[:@a, 5].each do |value|
  Base.read(BadName.new(value))
rescue TypeError => e
  puts e.message
end
