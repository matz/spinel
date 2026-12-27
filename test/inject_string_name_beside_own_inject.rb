# A String literal names the method for an Array, and stays a String for a class with an inject of its own.
class Own
  def inject(x) = x.class
  def reduce(a, x) = [a, x]
end
p Own.new.inject("gcd"), Own.new.reduce(1, "gcd")
p [1, 2].inject("+"), [12, 18].inject("gcd"), [12, 18].send(:inject, "gcd"), (4..6).reduce(2, "lcm")
