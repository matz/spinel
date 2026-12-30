# A rescued exception of a subclass with its own to_str as the subject:
# String#=== calls the subject's ==, so a String subclass matcher with its own
# == is refused.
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
  p((case $! when s then 1 else 0 end))
end
