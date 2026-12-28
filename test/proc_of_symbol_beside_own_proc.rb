# `proc(&:name)` is the Symbol's own lambda also where an unrelated class has a
# method named proc, which only its objects' calls reach.
class Own
  def proc(&b) = [:own, b ? 1 : 0]
  def go = proc(&:upcase)
end
class Other
  def made = proc(&:upcase)
end
add = proc(&:+)
p add.lambda?, add.call(1, 2), add.arity
plain = proc { |x| x }
p plain.lambda?, plain.call(3)
p Own.new.go, Own.new.proc
up = Other.new.made
p up.lambda?, up.call("a")
p Own.new.instance_eval { proc(&:upcase) }
p [1, 2].map(&proc(&:succ))
sub = lambda(&:-)
p sub.lambda?, sub.call(5, 3), sub.arity
p lambda(&:upcase).call("b"), Kernel.lambda(&:succ).call(1)
