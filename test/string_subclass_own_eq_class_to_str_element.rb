# A Class element with a class method to_str and a class method ==: String#===
# asks the element's ==, also in a boxed match.
class C
  def self.to_str = "q"
  def self.==(o) = true
end
class SS < String
  def ==(o) = true
end
s = SS.new("z")
p [C, "x"].any?(s)
