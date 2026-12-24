# A reopening of String that defines one of String's own bang methods
# after calls of it: the calls made before the reopening run the builtin's,
# the ones after run the new def.
def up(s) = s.upcase!
def trim(s) = s.strip!
def swap(s, a, b) = s.sub!(a, b)
def squash(s) = s.squeeze!

p up(+"ab"), up(+"AB")
p up(+{ k: "cd", j: :sym }[:k])
p trim(+"  x "), trim(+"x")
p swap(+"hello", "l", "L"), swap(+"abc", "z", "y")
p squash(+"aaabbb")

class String
  def upcase!
    :own_upcase
  end
  def strip!
    "stripped " + self
  end
  def sub!(a, b) = [a, b]
end

p up(+"ab")
p up(+{ k: "cd", j: :sym }[:k])
p trim(+" y ")
p swap(+"hello", "l", "L")
p squash(+"ccdd")
