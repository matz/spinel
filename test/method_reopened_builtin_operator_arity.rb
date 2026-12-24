# A Method of an operator the program defines on a builtin class (Range#===
# with an optional argument), taken by its name or a name read at run time:
# its arity and its parameters are the program's def's.
def id(v) = v
class Range
  def ===(a, b = 2)
    [a, b]
  end
  def zz(a, b = 2) = 1
end
n = (1..2).method(:===)
p n.arity, n.parameters, n.call(1)
n = (1..2).method(id(:===))
p n.arity, n.call(1), n.call(1, 3)
p (1..2).method(id(:zz)).arity
