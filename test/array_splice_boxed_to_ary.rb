# spinel: gc-stress
class Pair
  def to_ary = [1, 2]
end
class Child < Pair
  def to_ary = [4, 5]
end
def insert(x)
  a = [0, 3]
  p (a[1, 0] = x).equal?(x)
  p a
  b = [0, 2, 3]
  b[1..1] = x
  p b
end
insert(Pair.new)
insert(Child.new)
class Pair
  def to_ary(value) = [value]
end
class NilParts
  def to_ary = nil
end
class WrongParts
  def to_ary = 42
end
def splice(x)
  a = [0, 3]
  begin
    p (a[1, 0] = x).equal?(x)
    p a[1].equal?(x)
  rescue TypeError => error
    p error.message
    p a
  end
end
splice(NilParts.new)
splice(WrongParts.new)
