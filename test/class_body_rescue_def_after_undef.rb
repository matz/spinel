# A method taken away by a run-time name and made anew in a class body with a rescue of its own is the class's own again
class Redo
  def self.drop(name) = undef_method(name)
  def f = 1
  def g = 1
end
name = :f
Redo.drop(name)
p Redo.public_method_defined?(name, true)
class Redo
  def f = 2
rescue StandardError
  p :no
end
p Redo.public_method_defined?(name, true), Redo.public_method_defined?(p(:g), true)
