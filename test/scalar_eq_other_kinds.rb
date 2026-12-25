# ==, != and === of a number, a String, a Symbol or a Proc against a value of
# any other kind answer rather than being refused.
def exc
  raise "a"
rescue => x
  x
end
class Two
  def ==(o) = o == 2
end
x = exc
t = Time.at(0)
pr = proc { 1 }
big = 2**70
p 1 == x, 1.5 == x, "a" == x, :a == x, big == x, pr == x
p 1 != x, 1.5 != x, "a" != x, :a != x, big != x, pr != x
p 1 === x, 1.5 === x, "a" === x, :a === x, big === x
p 1 == t, "a" == /a/, :a == pr, 1.5 == t, pr == 1, pr == "a"
p 1 === [3], 1 === (1..2), 1.5 === { 1 => 2 }, :a === /a/, "a" === t, 1.5 === big, big === 1.5, (2.0**70) === big
p 2 == Two.new, 2 === Two.new, 3 == Two.new, 3 != Two.new
