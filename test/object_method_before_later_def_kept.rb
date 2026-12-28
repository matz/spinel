# Names whose later def keeps the old rule: a respond_to? beside the
# program's respond_to_missing?, and instance_variable_set. A call before
# the def must still see respond_to_missing? and ivars that were set.
class C
  def respond_to_missing?(m, priv = false) = m == :ghost
end
def q(o) = [o.respond_to?(:ghost), o.respond_to?(:nope)]
o = C.new
p q(o)
class C
  def respond_to?(m, priv = false) = super
end
p q(o)

class D
  def initialize = @a = 1
  def later = @b = 2
  def b? = defined?(@b)
end
class E
  def initialize = @v = 1
end
d = D.new
p d.b?, d.instance_variables
E.new.instance_variable_set(:@v, 2)
class E
  def instance_variable_set(n, x) = x
end
p E.new.instance_variable_set(:@v, 3)
