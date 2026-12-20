# The edit log wins over the source-order answer for this name alone.
class Edited
  def self.drop(name) = undef_method(name)
  def f = 1
  def g = 1
end
name = :f
Edited.drop(name)
p Edited.public_method_defined?(name, true)
p Edited.public_method_defined?(name, false)
p Edited.public_method_defined?(p(:g), true)

# The nested def ends the undef before the visibility word applies.
class Edited
  private def f = 2
  private :g
end
p Edited.private_method_defined?(name, true)
p Edited.public_method_defined?(name, true)
