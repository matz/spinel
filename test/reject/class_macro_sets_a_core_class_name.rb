# The macro gives the class a constant Symbol of its own, by a computed name or text, before it checks against Symbol.
class Field
  def self.option(constant, name, value)
    const_set(constant, nil)
    kind = Symbol === value
    define_method(name) { kind }
  end
  def self.text(constant, name, value)
    class_eval("#{constant} = nil")
    kind = Symbol === value
    define_method(name) { kind }
  end
  option :Symbol, :color, :red
end
class Other < Field
  text :Symbol, :shape, :round
end
p Field.new.color, Other.new.shape
