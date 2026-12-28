# A singleton method of BasicObject's does not replace File.join.
class BasicObject
  def self.join(*a) = "mine"
end
p File.join("a", "b")
