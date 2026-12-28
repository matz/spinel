# A class below the one with a class method to_str inherits it and adds a
# class method ==: String#=== asks that ==, also in a boxed match.
class K
  def self.to_str = "k"
end
class J < K
  def self.==(o) = true
end
class SS < String
  def ==(o) = true
end
p [J, "x"].any?(SS.new("z"))
