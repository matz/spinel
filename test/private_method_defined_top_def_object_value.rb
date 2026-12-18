# private_method_defined?(name, false) on Object held in a value: a
# top-level def is Object's own private method; a class below Object only
# inherits it.
def top_priv; :tp; end
class Sub; end
p((o = Object; o).private_method_defined?(:top_priv, false))
p((o = Object; o).private_method_defined?(:top_priv))
x = [Object, 1][0]
p x.private_method_defined?(:top_priv, false)
p x.method_defined?(:top_priv, false)
p Object.private_method_defined?(:top_priv, false)
y = [Sub, 1][0]
p y.private_method_defined?(:top_priv, false)
p y.private_method_defined?(:top_priv)
z = [Comparable, 1][0]
p z.private_method_defined?(:top_priv, false)

class Chk
  if (o = Object; o).private_method_defined?(:top_priv, false)
    def chk = :yes
  end
end
p Chk.new.chk
