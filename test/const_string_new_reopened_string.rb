# A constant assigned `String.new(...)` and mutated holds a shared String
# handle. In a program that reopens String, the constant is also guarded
# against a read while its own String.new runs; a guarded read handed on the
# bare handle, and the C did not compile.
class String
  def shout = upcase + "!"
end
X = String.new("a")
X << "b"
p X, X.shout, X.length, "#{X}z", X == "ab", [X], { k: X }
def same(s) = s
p same(X), X.dup, X.frozen?, X.equal?(X)
y = X; y << "c"; p X
puts X
case "abc" when X then puts "hit" end
p Object.const_get(:X), self.class.const_get("X").upcase
Object.const_get(:X) << "d"
p X
z = Object.const_get(:X); z << "e"; p X, z

class Term
  START = String.new("abc", encoding: Encoding::ASCII_8BIT)
  LATER = String.new("abc")
  LATER << "d"
  def later = LATER
  def same? = later.equal?(LATER)
  def add = LATER << "e"
  def loud = LATER.shout
end
p Term.const_get(:START), Term.const_get(:LATER)
["Term::START", "Term::LATER"].each { |n| p Object.const_get(n) }
p Term::START.bytes
t = Term.new
p t.later, t.same?, t.add, t.loud, Term::LATER
