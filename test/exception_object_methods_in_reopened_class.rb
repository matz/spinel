# ... and by a reopened builtin exception class's, which a class's own hides.
class StandardError
  def hash = 3
  def eql?(o) = "std"
  def <=>(o) = 4
  def itself = "std itself"
  def dup = "std dup"
end
class My < ArgumentError
  def dup = "my dup"
  def <=>(o) = "my"
end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
a = get(My)
b = get(KeyError)
s = get(NotImplementedError)
p a.hash, b.hash, s.hash == 3
p a.eql?(1), b.eql?(1), s.eql?(1), s.eql?(s)
p (a <=> 1), (b <=> 1), (s <=> 1), (s <=> s)
p a.itself, b.itself, s.itself.message
p a.dup, b.dup, s.dup.message
