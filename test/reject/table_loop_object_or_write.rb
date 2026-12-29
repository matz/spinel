# A table's object may be nil or false, which only the program finds out: a
# class method's `value ||= 9` on it is not settled as the program compiles.
class Options
  def self.opt(name, value)
    value ||= 9
    class_variable_set(:@@last, name)
    define_method(name) { value }
  end
  T = { a: nil.itself, b: [1] }.freeze
  T.each { |name, value| opt(name, value) }
end
p Options.new.a, Options.new.b
