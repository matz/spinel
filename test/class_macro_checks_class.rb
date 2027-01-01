# A class macro that asks the class of a value it is given: `is_a?`, `===`, a `case` on classes. And its own name.
class Field
  def self.option(name, value)
    raise ArgumentError, "bad name #{name}" unless name.is_a?(Symbol) || name.kind_of?(String)
    raise ArgumentError, "bad value" if value.instance_of?(Object)
    name = name.to_sym if String === name
    value = [value] unless value.is_a?(Array)
    define_method(name) { value }
  end

  def self.kind(name, value)
    case value
    when Symbol, String then kind = :word
    when Numeric then kind = :number
    when nil then kind = :none
    else kind = :other
    end
    define_method(name) { kind }
  end

  def self.sized(name, value)
    size = value.is_a?(Enumerable) && !value.is_a?(Hash) ? :list : :single
    define_method(name) { size }
  end

  def self.named(name)
    macro = __method__
    define_method(name) { macro }
  end

  option :color, :red
  option "width", [1, 2]
  kind :a, :x
  kind :b, "s"
  kind :c, 2.5
  kind :d, nil
  kind :e, [1]
  sized :list, [1, 2]
  sized :table, { x: 1 }
  named :who
end

f = Field.new
p f.color, f.width
p f.a, f.b, f.c, f.d, f.e
p f.list, f.table, f.who

# a reopened core class is the same class
class Symbol
  def shout = to_s.upcase
end
class Loud
  def self.word(name, value)
    raise ArgumentError, "bad" unless value.is_a?(Symbol)
    define_method(name) { value.shout }
  end
  word :hey, :you
end
p Loud.new.hey
