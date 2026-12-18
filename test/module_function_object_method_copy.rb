# module_function of a name the module has no method of copies Object's
# (a top-level def), as CRuby looks there next: the module's copy answers.
def a = 1
def b(x, y = 2) = x + y
module M
  module_function :a
end
module N
  def own = :own
  module_function :own, :b
end
p M.a
p N.own
p N.b(1)
p N.b(1, 5)
