# A class macro handed a class or another constant: the methods it defines
# by a name it computes read that constant.
class Part
  def label = "part"
end
class OptionError < StandardError; end

class Options
  LIMIT = 3

  # an argument, read in two methods
  def self.option(name, type)
    define_method("#{name}=") do |v|
      raise TypeError, "#{name} wants #{type}" unless v.is_a?(type)
      instance_variable_set("@#{name}", v)
    end
    define_method(name) { instance_variable_get("@#{name}") }
    define_method("#{name}_type") { type }
  end
  option :title, String
  option :size, Integer

  # a keyword with a default, in a loop
  def self.typed(*names, type: String)
    names.each { |n| define_method("#{n}?") { |v| type === v } }
  end
  typed :a, :b
  typed :c, type: Comparable

  # a class of the program's own, one written in the class itself, a number
  class Inner
    MAX = 9
    def label = "inner"
  end
  def self.build(name, klass = Part)
    define_method(name) { klass.new.label }
  end
  build :part
  build :inner, Inner
  def self.above(name, limit)
    define_method(name) { |x| x > limit }
  end
  above :big?, LIMIT
  def self.max(name, klass)
    define_method(name) { klass::MAX }
  end
  max :top, Inner

  # one written over before the method is defined, one handed on
  def self.pick(name, type)
    type = Float if name == :second
    define_method(name) { type }
  end
  pick :first, String
  pick :second, String
  def self.both(name, type)
    pick(name, type)
    pick("#{name}_too", Symbol)
  end
  both :third, Integer

  # an error to raise and rescue
  def self.guard(name, error)
    define_method(name) do |bad|
      raise error, "bad" if bad
      "fine"
    rescue error => e
      "#{e.class}: #{e.message}"
    end
  end
  # what the parameter is, not what it holds
  def self.asked(name, type, limit = 3)
    define_method(name) { [defined?(type), defined?((type)), defined?(((limit))), defined?(type.name), defined?(nope)] }
  end
  asked :what, String

  # a list of constants
  def self.kinds(name, *types) = define_method(name) { types }
  kinds :both, String, Integer

  guard :check, OptionError
  guard :verify, ArgumentError
end

class MoreOptions < Options
  option :parts, Array
  build :other
end

o = MoreOptions.new
o.title = "x"
o.size = 2
o.parts = [1]
p o.title, o.size, o.parts, o.title_type, o.size_type, o.parts_type
begin
  o.size = "big"
rescue TypeError => e
  puts e.message
end
p o.a?("s"), o.b?(1), o.c?("s"), o.c?(nil)
p o.part, o.inner, o.other, o.big?(4), o.big?(3), o.top
p o.first, o.second, o.third, o.third_too
p o.check(true), o.check(false), o.verify(true), o.what, o.both
