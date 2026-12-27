# ... and one made in `class << Integer` gives `+` a body that takes a nil.
class << Integer
  def plus = define_method(:+) { |other| 5 }
end
Integer.plus

def pick(i) = i > 5 ? i : nil

def added(i)
  k = pick(i)
  r = 3 + k
  p r
  k
end

p added(9), added(1)
