require_relative "strcmp"
def compare(a, b)
  p StringCmp.compare(a, b), StringCmp.equal(a, b)
end
compare("a", "b")
compare("a", "ab")
compare("a\0z", "a\0b")
compare("", "")
compare("a", "a".b)
compare("é", "é".b)
compare("é".b, "é")
class Other
  def ==(s) = true
end
class Text
  def to_str = "b"
  def ==(s) = true
end
class SubStr < String
  def ==(other) = false
end
class BoomText
  def to_str = "a"
  def ==(other) = raise("eq boom")
end
p StringCmp.equal("a", nil), StringCmp.equal("a", :a)
p StringCmp.equal("a", Other.new), StringCmp.equal("a", Text.new)
p StringCmp.equal(SubStr.new("a"), "a"), StringCmp.equal(SubStr.new("a"), SubStr.new("a")), StringCmp.equal(SubStr.new("a"), "b")
p StringCmp.equal(SubStr.new("a"), Text.new)
begin
  StringCmp.equal("a", BoomText.new)
rescue RuntimeError => e
  p e.message
end
