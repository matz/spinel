# spinel: reject-unsupported: Module#remove_method is supported as a statement
# ... where the method behind a method the remove may take away is private
# and the method public: a call that reached it would raise there.
class Base
  private def tag = "base"
  def call_tag = tag
end
class Box < Base
  def self.forget(name) = remove_method(name)
  def tag = "box"
end
names = [:tag, :other]
Box.forget(names[0])
p Box.new.call_tag
p Base.new.call_tag
