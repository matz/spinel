# The Array Object's method puts in an ivar is the one the class's and main's own code push to
def bump(i) = (@n ||= []) << i
class E
  def go = bump(3)
  def own = (@n ||= []) << 4
  def n = @n
end
e = E.new
a = e.send(:bump, 1)
e.own
p a, e.n
def note(i) = (@m ||= []) << i
class N
  def go = note(3)
end
m = method(:note)
$q = m
a = m.call(11)
note(12)
p a, note(14)
p N.new.go
