Row = Struct.new(:value)
def Row.method_missing(name, *args) = [name, args]

def argument
  p :argument
  1
end

def read
  p Row.saved(argument)
end

read
class << Row
  alias saved []
  def test = self.public_send(:saved, 2)
end
read
p Row.test
class << Row
  private :saved
end
read
p Row.test

def build(k)
  p k.saved(3)
  p k.public_send(:saved, 4)
  p k.send(:saved, 5)
end
build(Row)
class << Row
  public :saved
end
build(Row)
