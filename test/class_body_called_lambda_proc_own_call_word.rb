# A program's own Proc#call runs instead of the literal, so the literal's
# word does not apply.
class Proc
  def call(*) = :own
end
class B
  -> { private }.call
  def g = 1
end
p B.public_method_defined?(:g)
