# A reopened core class follows the rules of a program's class: a call that
# runs before the reopening's def of one of the class's own methods answers
# with the builtin's, and one after it with the program's.
def rev(v) = v.reverse
def fst(a) = a.first
def fe(h) = h.fetch(:a)
def sz(s) = s.length
def nx(i) = i.succ
def ab(f) = f.abs
def sent(v) = v.send(:upcase)
def blk(a) = a.map { |x| x.succ }

p rev(+"abc")
p fst([1, 2])
p fe({a: 1})
p sz(:ab)
p nx(3)
p ab(-1.5)
p sent(+"up")
p blk([1, 2])
early = (+"cd").method(:upcase)

class String
  def reverse = :own_reverse
  def upcase = :own_upcase
end
class Array
  def first = :own_first
end
class Hash
  def fetch(k) = :own_fetch
end
class Symbol
  def length = 99
end
class Integer
  def succ = :own_succ
end
class Float
  def abs = :own_abs
end

p rev(+"abc")
p fst([1, 2])
p fe({a: 1})
p sz(:ab)
p nx(3)
p ab(-1.5)
p sent(+"up")
p blk([1, 2])
p early.call
p (+"ef").method(:upcase).call
