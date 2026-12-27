# prepending a module brings the modules the module itself prepends
module A
  def who = [:a, *super]
  def who_a = :a
end
module Outer
  prepend A
  def who = [:outer, *super]
end
class N
  prepend Outer
  def who = [:n]
end

p N.ancestors.first(3)
p N.new.who
p N.new.who_a
p N.new.respond_to?(:who_a), N.include?(A), N.new.is_a?(A)

# a prepend the module gets afterwards is not brought to an earlier call
module B
  def who = [:b, *super]
end
module Later
  def who = [:later, *super]
end
class M
  prepend Later
  def who = [:m]
end
p M.new.who
module Later
  prepend B
end
