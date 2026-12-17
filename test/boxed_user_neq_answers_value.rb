# A boxed receiver's != reaches a program's own !=, which may answer
# something other than a bool and take any arguments.
class W
  def !=(*a) = a.length
end
class V
  def !=(o) = :neq
end
w = [W.new, "s"][0]
p w.!=(1, 2)
p w.!=(1)
p(w != 3)
v = [V.new, 1][0]
p(v != 2)
s = ["s", W.new][0]
p(s != "t")
p(s != "s")
n = [1, W.new][0]
p(n != 1)
if w != 0 then p :yes end
