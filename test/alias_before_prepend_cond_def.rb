# An alias made in a class body before `prepend M` names the class's own
# method, also where M's method of the name is defined under a condition
# the run decides: the alias does not answer with M's method.
module M
  if ARGV.empty? then def foo = "M+" + super end
end
class P
  def foo = "P"
end
class C < P
  def foo = "C+" + super
  alias_method :bar, :foo
  prepend M
end
class D
  def foo = "D"
  alias baz foo
  prepend M
end
c = C.new
p c.foo, c.bar
d = D.new
p d.foo, d.baz
