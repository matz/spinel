# spinel: reject-unsupported: Module#remove_method is supported as a statement
# ... where the name may be a builtin's the method stands in front of (to_s).
class Box
  def self.forget(name) = remove_method(name)
  def to_s = "box"
end
names = [:to_s, :other]
Box.forget(names[0])
puts Box.new.to_s
