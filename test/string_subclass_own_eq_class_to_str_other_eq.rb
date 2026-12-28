# A class method to_str of one class and a class method == of another: a
# builtin element of a boxed match has no to_str, so it is not equal.
class K
  def self.to_str = "k"
end
class J
  def self.==(o) = true
end
class SS < String
  def ==(o) = true
end
p [3, :a].any?(SS.new("z"))
p [K, "x"].any?(SS.new("z"))
