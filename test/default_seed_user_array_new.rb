# spinel: gc-stress
# An Array.new the program defines builds what its body says: a default
# written as `Array.new(0) { W.new }` is no evidence that the parameter holds
# only W, whatever the builtin's block would build.
class W
  def initialize(n = 1) = @n = n
  def n = @n
  def tag = "w"
end
class V < W
  def tag = "v"
end
class O
  def n = 100
  def tag = "o"
end
class Array
  def self.new(*) = [O.new]
end
def m(attrs = Array.new(0) { W.new(2) })
  attrs.map { |a| a.n.to_s + a.tag }.join(",")
end
puts m([W.new(3)])
puts m
