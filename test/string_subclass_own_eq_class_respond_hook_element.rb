# A Class element whose class method respond_to_missing? says yes to to_str,
# with a class method ==: CRuby's String#=== asks the element's ==, so a boxed
# match must not say false. (Both == agree here: Spinel's boxed path asks the
# pattern's ==, a gap listed in the PR.)
class H
  def self.respond_to_missing?(n, p = false) = true
  def self.==(o) = true
end
class SS < String
  def ==(o) = true
end
p [H, "x"].any?(SS.new("z"))
