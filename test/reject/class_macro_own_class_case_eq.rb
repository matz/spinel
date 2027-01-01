# The program reopens Class with a === of its own, which a class macro's `case` on classes runs.
class Class
  def ===(other) = false
end
class Field
  def self.option(name, value)
    case value
    when Symbol then kind = :symbol
    else kind = :other
    end
    define_method(name) { kind }
  end
  option :color, :red
end
p Field.new.color
