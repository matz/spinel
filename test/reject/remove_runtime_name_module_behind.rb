# spinel: reject-unsupported: Module#remove_method is supported as a statement
# ... where the method behind a method the remove may take away is a
# module's the class includes: no guarded method to hand the call on to.
module Plain
  def tag = "plain"
end
class Box
  include Plain
  def self.forget(name) = remove_method(name)
  def tag = "box"
end
names = [:tag, :other]
Box.forget(names[0])
p Box.new.tag
