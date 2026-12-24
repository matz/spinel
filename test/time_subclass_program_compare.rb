# A ==, != or === the program defines above a Time subclass answers for its objects.
module Same
  def !=(o) = :differs
end
class Time
  include Same
  def ==(o) = true
  def ===(o) = :same
end
class T < Time; end
def m(n) = n ? T.at(1) : nil
x = m(true)
p T.at(1) == nil, x == nil
p T.at(1) != T.at(1), x != nil
p T.at(1) === nil, x === nil
def r(y) = p(y == nil, y != y, y === nil)
r([T.at(1), 2][0])
