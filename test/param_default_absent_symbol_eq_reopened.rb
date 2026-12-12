# A moved default's omission check is the builtin Symbol#==: a program that
# reopens Symbol#== does not change which arguments read as omitted
class Symbol
  def ==(o) = true
end
def m(a = [1][0], b = $_) = a
p m(5), m
def pre(a = (seen = true)) = [a, seen]
p pre(6), pre
