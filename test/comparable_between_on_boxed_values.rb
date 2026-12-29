# between? defined in Comparable, called on a value whose class only the run time knows, from a method that runs on
# both sides of the definition and from ones that run after it.
def early(v) = v.between?(1, 9)
p early(5), early(0.5)
module Comparable
  def between?(a, b) = [:cmp, a]
  def clamp(a, b) = :clamped
end
class C
  include Comparable
  def <=>(x) = 0
  def ask(v) = [v.clamp(1, 2), v.between?(1, 2)]
end
def f(v) = v.between?("a", "c")
p f(5), f("b"), f(:a), f(2.5), f(C.new), C.new.ask(1), C.new.ask("s")
[1, "s", 2**70, 3r, :a, C.new, nil, [1]].each do |v|
  p v.between?(1, 2)
rescue NoMethodError => e
  puts e.message
end
p 1.between?(1, 2), "s".between?("a", "b"), "s".clamp("a", "b")
