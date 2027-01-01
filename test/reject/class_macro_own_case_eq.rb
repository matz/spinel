# The program gives Symbol a === of its own, so a class macro's `Symbol === value` is not answered when it is compiled.
def Symbol.===(other) = false
class Field
  def self.option(name, value)
    value = Symbol === value
    define_method(name) { value }
  end
  option :color, :red
end
p Field.new.color
