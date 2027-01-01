require_relative "excstr"
class OwnError < StandardError; end
class Text
  def to_str = "converted"
end
e = ExcStr.make(OwnError, "a\0b")
p e.class, e.message.bytes
p ExcStr.make(OwnError, "").message
p ExcStr.make(ArgumentError, "a\0b").message.bytes
p ExcStr.make(ArgumentError, Text.new).message
begin
  ExcStr.fail_with("échec")
rescue ArgumentError => e
  p e.class, e.message
end
begin
  ExcStr.make(ArgumentError, 5)
rescue TypeError => e
  p e.message
end
["", "a\0b", "plain"].each do |source|
  text = +source
  error = ExcStr.make(ArgumentError, text)
  text << "!"
  p error.message.bytes, error.message.equal?(text)
end
text = +""
error = ExcStr.make(OwnError, text)
text << "later"
p error.message
["abc".freeze, "".freeze, "a\0b".freeze].each do |literal|
  error = ExcStr.make(ArgumentError, literal)
  p error.message.bytes, error.message.equal?(literal), error.message.frozen?
end
