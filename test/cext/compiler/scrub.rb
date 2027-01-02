require_relative "scrub"
p CleanBytes.clean("東京", nil)
p CleanBytes.clean("\xff".b, nil)
bad = "a\xff\0b\xe3\x81"
p CleanBytes.clean(bad, nil).bytes
p CleanBytes.clean(bad, "?")
p CleanBytes.clean(bad, "")
p CleanBytes.clean(bad, nil) { |part| part.bytes.inspect }
p bad.bytes
[42, "\xff", "\xff".b].each do |replacement|
  begin
    p CleanBytes.clean(bad, replacement)
  rescue => e
    p e.class
  end
end
begin
  p CleanBytes.clean(bad, "?") { "!" }
rescue => e
  p e.class
end
class ScrubReplacement
  def to_str = "ok"
end
p CleanBytes.clean(bad, ScrubReplacement.new)
changing = "a\xff".dup
begin
  p CleanBytes.clean(changing, nil) { changing.replace("changed"); "?" }
rescue RuntimeError => e
  p e.message
end
p CleanBytes.clean("a\xff" * 40, nil) { "xyz".dup }.bytesize

# a to_str that changes the receiver
class ChangingReplacement
  def initialize(str, bytes) = (@str, @bytes = str, bytes)
  def to_str
    @str.replace(@bytes)
    "?"
  end
end
["changed", "", "é", "zz\xfe\xfe", "b\xff".b, "é".b].each do |bytes|
  str = "a\xff".dup
  result = CleanBytes.clean(str, ChangingReplacement.new(str, bytes))
  p result, result && result.encoding, str.encoding
end

# the bytes before a span of valid text look like the header of a String
[0, 1, 128, 255].each do |fill|
  bytes = ([fill] * 40 + [0xfd] + "é日".bytes).pack("C*").force_encoding("UTF-8")
  result = CleanBytes.clean(bytes, nil) { "é" }
  p result.encoding, result.bytesize, result[-2..]
end
header = ("\0" * 11 + "\x80" + "\0" * 12 + "\xfdé").force_encoding("UTF-8")
result = CleanBytes.clean(header, nil) { "?" }
p result.encoding, result.bytes
