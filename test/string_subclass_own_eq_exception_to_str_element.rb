# A rescued exception of a subclass with its own to_str and ==: CRuby's
# String#=== asks the exception's ==, so a boxed match must not say false.
# (Both == agree here: Spinel's boxed path asks the pattern's ==.)
class My < StandardError
  def to_str = "m"
  def ==(o) = true
end
class SS < String
  def ==(o) = true
end
s = SS.new("z")
begin
  raise My
rescue
  p [$!, "x"].any?(s)
end
