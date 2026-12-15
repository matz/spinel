# A String == the program defines is what == and != call on a boxed String,
# and what != calls on a String typed as one; != negates the == it finds.

class String
  def ==(o) = o.is_a?(Integer) ? true : equal?(o)
end

x = ["s", 1].first
p x == 1, x != 1, x == "s", x != "s", x == "t", x != "t"
p ["s", 1].map { |e| e != 1 }
p ["s", 1].map { |e| e == 1 }
a = "s"
p a == 1, a != 1, a == "t", a != "t"
p "s" != 1, "s" == 1
puts "ne" if x != 1
puts "eq" if x == 1
puts(x != 1 ? :yes : :no)
y = (x != 2)
p y
def f(v) = v != 5
p f("s"), f(5)
