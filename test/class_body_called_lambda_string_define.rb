# A define_method with a String name of another method keeps lambda { }[]
# rewritten.
class Other
  define_method("unrelated") { 0 }
end
class A
  lambda { private }[]
  def f = 1
end
p A.private_method_defined?(:f)
