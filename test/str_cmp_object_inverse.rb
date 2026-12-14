# String#<=> against an object that is no String asks the object to compare
# itself against the String and negates the answer (nil stays nil), the
# object's own <=> or a program's Object#<=>, for a String held typed or
# boxed. A Symbol held boxed answers nil.
class Object
  def <=>(other) = 5
end

class R; end

class Q
  def <=>(other) = -3
end

class N
  def <=>(other) = nil
end

r = R.new
p("a" <=> r)
p("a" <=> Q.new)
p("a" <=> N.new)
s = ["a", 1][0]
p(s <=> r)
p(s <=> Q.new)
p(s <=> N.new)
t = [:a, 1][0]
p(t <=> Q.new)
p("a" <=> "b")
