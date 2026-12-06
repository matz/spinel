# `k.new("x")` on a String subclass with no initialize of its own, the class
# held in a value (a method's parameter or answer, an Array element): String's
# new builds the String and an instance of the subclass takes it, as the
# constant `S.new("x")` does. The class-value switch had no arm for such a
# class and raised NoMethodError (ActiveSupport's StringInquirer shape).
# String's own keywords (capacity:, encoding:) reach it too.

class Inquirer < String
  def production? = self == "production"
end
class Tagged < String; end
class Own < String
  def initialize(x) = super(x * 2)
end

def id(v) = v
def mk(k) = k.new("production")

a = id(Inquirer).new("production")
p a, a.class, a.production?
b = mk(Inquirer)
p b, b.class, b.production?, b.size
c = [Tagged, Inquirer][1].new("dev")
p c, c.class, c.production?
d = [Inquirer, Tagged][1].new("t")
p d, d.class, d + "!"
e = id(Tagged).new("w", capacity: 10)
p e, e.class, e.encoding
f = id(Tagged).new("é", encoding: "BINARY")
p f, f.class, f.encoding
p id(String).new("s", capacity: 4)
p id(Own).new("ab"), id(Own).new("ab").class
p id(Tagged).new, id(Tagged).new.class

begin
  id(Tagged).new("a", "b")
rescue ArgumentError => ex
  p ex.message
end
begin
  id(Tagged).new(1)
rescue TypeError => ex
  p ex.message
end
begin
  id(Tagged).new("a", capacity: "x")
rescue TypeError => ex
  p ex.message
end
