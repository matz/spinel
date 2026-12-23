# A called visibility literal in parentheses, `(proc { private }).call`,
# sets the class body default for the defs after it, as the bare one does
class E
  (proc { private }).call
  def c = 3
end
p E.private_method_defined?(:c)
class F
  ((-> { private })).call
  def d = 3
  (lambda { public }).()
  def e = 4
end
p F.private_method_defined?(:d), F.public_method_defined?(:e)
