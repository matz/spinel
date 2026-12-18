Row = Struct.new(:value)

def operand(n)
  p n
  n
end

def read
  p Row.saved(operand(1))
  p Row.send(:saved, operand(2))
end

def Row.saved(n) = [:prior, n]
read
class << Row
  alias saved []
end
read
