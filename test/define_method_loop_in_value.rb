# A loop over literal names that defines a method for each, written inside a
# value (an argument, an operand), defines them where it runs: none before it,
# all of them after it, as the same loop written as a statement does.
def id(v) = v
class C
  p instance_methods(false).size
  id([:p1, :p3].each { |n| define_method(n) { 2 } })
  p instance_methods(false).sort
  p method_defined?(:p1)
end
p C.new.p1 + C.new.p3
p C.method_defined?(:p3)

class D
  p instance_methods(false).size
  p([:q1, "q2"].each { |n| define_method(n) { 3 } }.size)
  p instance_methods(false).sort
end
p D.new.q2
