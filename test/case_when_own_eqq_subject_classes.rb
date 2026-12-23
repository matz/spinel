# `case x when m` calls m's own ===, which the runtime does with the subject:
# its parameter takes every class the subject may be, though the program's one
# direct call of === hands it another. The object reaches no other builtin.
class A
  def tagged = "a"
  def only_a = 1
end

class B
  def tagged = "b"
  def only_b = [:b]
end

class C
  def tagged = 3
end

class Matcher
  def initialize(tag) = @tag = tag
  def ===(other) = other.tagged == @tag
end

m = Matcher.new("b")
p(m === A.new)
[A.new, B.new, C.new].each do |x|
  case x
  when m then p :b
  else p :none
  end
end
