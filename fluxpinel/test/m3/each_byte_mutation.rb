text = +"ab"
result = text.each_byte do |byte|
  p byte
  text << "c" if text.bytesize == 2
end
p result.equal?(text)
text.each_byte { |byte| p byte; text.clear }
p text.each_byte { raise }

bytes = +"\x00\xffé"
def bytes.bytes = raise("unexpected bytes")
bytes.each_byte { |byte| p byte }
p bytes.each_byte { |byte| break byte }
begin
  bytes.each_byte(1) { }
rescue ArgumentError => e
  p e.message
end
