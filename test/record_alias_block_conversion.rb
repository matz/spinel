Row = Struct.new(:x)
class << Row
  alias saved []
end
def operand
  p :operand
  nil
end
p Row.private_class_method(:saved, &operand)
p Row.respond_to?(:saved)
class Operand
  def to_proc
    p :converted
    proc { p :ignored }
  end
end
Row.public_class_method(:saved, &Operand.new)
p Row.respond_to?(:saved)
