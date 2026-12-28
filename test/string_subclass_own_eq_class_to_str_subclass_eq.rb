# A class below the one with a class method to_str inherits it and adds a
# class method ==: CRuby's String#=== asks that ==, so a boxed match must not
# say false. (Both == agree here: Spinel's boxed path asks the pattern's ==.)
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
