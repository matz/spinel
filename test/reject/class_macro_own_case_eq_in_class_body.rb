# A core class's own ===, made in its body, or Class's: a class macro's `Symbol === value` is not answered when it is compiled.
class Symbol
  class << self
    def ===(other) = false
  end
end
class Field
  def self.option(name, value)
    value = Symbol === value
    define_method(name) { value }
  end
  option :color, :red
end
p Field.new.color
