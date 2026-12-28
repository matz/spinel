# A Class element whose class method respond_to_missing? says yes to to_str,
# with a class method ==: String#=== asks the element's ==, also in a boxed
# match.
class H
  def self.respond_to_missing?(n, p = false) = true
  def self.==(o) = true
end
class SS < String
  def ==(o) = true
end
p [H, "x"].any?(SS.new("z"))
