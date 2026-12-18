# String#<=> against an object with no to_str asks the object to compare
# itself and negates the answer; here the object's class reaches a <=>
# defined only in a reopened Object.
class Object
  def <=>(other) = other.is_a?(String) ? 5 : 3
end
class R; end
class S; end
p("a" <=> R.new)
s = ["a", 1][0]
p(s <=> R.new)
p("b" <=> S.new)
p(R.new <=> R.new)
