# A push or an element store of another kind through self in a method
# added to Array widens the caller's Array, as a push through a method's
# parameter does
class Array
  def push_s = self << "s"
  def push2 = push(:t, 2.5)
  def set0 = self[0] = :x
  def via_push = push_s
end

a = [1]
a.push_s
p a
b = [1, 2]
b.set0
p b
c = ["q"]
c.push2
p c
d = [3]
d.via_push
p d
