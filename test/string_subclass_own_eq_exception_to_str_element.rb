# A rescued exception of a subclass with its own to_str and ==: String#===
# asks the exception's ==, also in a boxed match.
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
