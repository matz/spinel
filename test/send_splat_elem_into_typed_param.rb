# A send by a computed name with a typed Array splat: one of the methods the
# name may select takes a String where the splat holds Integers. That arm is
# never the one the run picks here, and the program builds and answers as
# CRuby does.
def call(o, n, *args)
  o.send(n, *args)
end

class Calc
  def opt(a, b = 10) = "opt #{a} #{b}"
  def scale(f, k = 2) = "scale #{f * k}"
end

c = Calc.new
puts call(c, "o" + "pt", 1)
args = [6, 7]
puts c.send("o" + "pt", *args)
floats = [1.5]
puts c.send("sc" + "ale", *floats)
