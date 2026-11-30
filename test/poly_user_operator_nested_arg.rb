# An operator on a receiver that may be a program's object defining it, with
# a long nested argument: the build stays quick (each builtin-only answer
# of the argument is inferred once, not once per asker at every level).
class N
  def >(other) = false
end
def f(x) = x > 1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 9 + 10 + 11 + 12
p f(0)
p f(N.new)
