# An Integer with a to_path of the program's is a path: Dir[1] globs it.
class Object
  def to_path = "__no_such_path__"
end
p Dir[1]
