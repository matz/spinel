values = [true, false, 1, 2**80, /a/, /a/.match("a"), proc {}, Time.at(0),
          1..3, 1.5..2.5, "a".."b", Fiber.current]
def classes(values)
  values.map { |v| [v.class, v.is_a?(v.class)] }
end
p classes(values), classes(values.reverse)

class Object
  def kind_label = self.class.name
end
p values.map { |v| v.kind_label }
class TrueClass
  def kind_label = :yes
end
class Integer
  def kind_label = :number
end
p values.map { |v| v.kind_label }
