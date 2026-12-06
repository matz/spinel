# spinel: reject-unsupported: Module#remove_method is supported as a statement
# ... where the program has a method_removed hook, which the remove would run.
class Box
  def self.method_removed(name) = puts("removed #{name}")
  def self.forget(name) = remove_method(name)
  def tag = "box"
end
names = [:tag, :other]
Box.forget(names[0])
