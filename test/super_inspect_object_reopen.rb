class Object
  def inspect = "obj"
end
class J
  def inspect = super
end
p J.new
