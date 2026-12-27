# `nil` in one branch and an empty `[]` / `{}` in an else is nil or the container, never typed nil
c = ARGV.size > 0
x = (c ? nil : [])
p x
x << 1
p x
p((c ? nil : {}))
y = if c then nil else [] end
p y
p((c ? nil : (c ? nil : [])))
X = (1 > 2 ? nil : [])
p X, X.size
@h = { k: (c ? nil : {}) }
p @h
def g(a) = p(a)
g(c ? nil : Array.new)
def tail(c)
  return nil if c
  []
end
p tail(c), tail(true)
def hash_tail(c)
  return if c
  {}
end
p hash_tail(c)
z = (c ? [] : nil)
p z
p((z.size rescue :no))
# a nil Array equals no empty literal, on either side
def ea(c) = c ? nil : []
def ia(c) = c ? nil : [1]
def er(c)
  return nil if c
  []
end
def el(c) = c ? [] : nil
x = (ARGV.empty? ? nil : [])
p ea(true) == [], ea(false) == [], [] == ea(true), [] != ea(true), ea(true) != []
p er(true) == [], el(false) == [], [] == el(true), x == [], [] == x
p ia(true) == [], ia(false) == [1], [[]].include?(ea(true)), ea(true).eql?([]), [] === ea(true)
# two kinds which hold nil are equal as two nils, and as nothing else
def na(c) = c ? nil : []
def nh(c) = c ? nil : {}
def ns(c) = c ? nil : ""
def ni(c) = c ? nil : 0
class Obj; end
def no(c) = c ? nil : Obj.new
p na(true) == {}, na(true) != {}, na(false) == {}, nh(true) == [], [] == nh(false)
p na(true) == nh(true), nh(true) == na(true), na(true) != nh(true), na(false) == nh(false)
p ns(true) == na(true), na(true) == ni(true), ni(true) == ns(true), no(true) == na(true), no(true) == nh(true)
p ns(false) == na(false), ni(false) == ns(false), no(false) == na(false), na(true) == ns(false), ns(true) == []
