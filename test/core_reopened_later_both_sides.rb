# A method called ahead of a def in a reopened builtin class runs the
# builtin's, and the program's after it, from one place in the program.
def call_digits(x) = x.digits
def call_gcd(x, y) = x.gcd(y)
def text(x) = x.to_s
def show(x) = x.inspect
def both = [call_digits(12), call_gcd(12, 8), text("q"), show("q"), text(5), text(:a), text(1.5)]

both.each { |x| puts x.class }
p call_digits(12), call_gcd(12, 8), text("q") == "q", text(5) == "5", text(:a) == "a", text(1.5) == "1.5"
p show("q").size
class Integer
  def digits(*) = [:mine, self]
  def gcd(other) = :gcd
  def to_s(*) = "int"
end
class String
  def to_s = "str"
  def inspect = "shown"
end
class Symbol; def to_s = "sym"; end
class Float; def to_s = "flo"; end
p call_digits(12)[0], call_gcd(12, 8)
puts text("q"), show("q"), text(5), text(:a), text(1.5)
