# Reader methods of the two conversion error classes, for conversions
# among UTF-8, US-ASCII and ASCII-8BIT.
def undef_info(e)
  p e.class
  p e.error_char, e.source_encoding_name, e.destination_encoding_name
  p e.source_encoding, e.destination_encoding
end

def invalid_info(e)
  p e.class
  p e.error_bytes, e.readagain_bytes, e.incomplete_input?
  p e.source_encoding_name, e.destination_encoding_name
  p e.source_encoding, e.destination_encoding
end

begin
  "é".encode("US-ASCII")
rescue => e
  undef_info(e)
end

begin
  "x😀".encode(Encoding::US_ASCII)
rescue Encoding::UndefinedConversionError => e
  undef_info(e)
end

begin
  "é".encode("ASCII-8BIT")
rescue => e
  undef_info(e)
end

begin
  "a\xffb".b.encode("UTF-8")
rescue => e
  undef_info(e)
end

begin
  "\xff".b.encode("US-ASCII")
rescue => e
  undef_info(e)
end

begin
  "\xff".encode("US-ASCII")
rescue => e
  invalid_info(e)
end

begin
  "ab\xe3\x81".encode("US-ASCII")
rescue => e
  invalid_info(e)
end

begin
  "\xff".encode("UTF-8", "US-ASCII")
rescue => e
  invalid_info(e)
end

begin
  "é".encode("US-ASCII", "UTF-8")
rescue Encoding::InvalidByteSequenceError, Encoding::UndefinedConversionError => e
  p e.class
  p e.respond_to?(:error_char), e.respond_to?(:error_bytes)
end

["ab\xe3\x81c", "\xc3(", "\xf0\x9f", "\x80a"].each do |str|
  begin
    str.encode("US-ASCII")
  rescue Encoding::InvalidByteSequenceError => e
    p [e.message, e.error_bytes, e.readagain_bytes, e.incomplete_input?]
  end
end

made = Encoding::UndefinedConversionError.new("x")
p [made.error_char, made.source_encoding_name, made.destination_encoding_name, made.source_encoding, made.destination_encoding]
made = Encoding::InvalidByteSequenceError.new("x")
p [made.error_bytes, made.readagain_bytes, made.incomplete_input?, made.source_encoding_name]

p Encoding::UndefinedConversionError.new("x").respond_to?(:error_char)
p Encoding::UndefinedConversionError.new("x").respond_to?(:error_bytes)
p Encoding::InvalidByteSequenceError.new("x").respond_to?(:error_bytes)
p Encoding::InvalidByteSequenceError.new("x").respond_to?(:error_char)
p RuntimeError.new("x").respond_to?(:error_char)
p RuntimeError.new("x").respond_to?(:incomplete_input?)

begin
  RuntimeError.new("x").error_bytes
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "X")
end

errs = []
["é", "\xff"].each do |s|
  begin
    s.encode("US-ASCII")
  rescue => x
    errs << x
  end
end
errs.each { |x| p [x.class, x.source_encoding_name, x.respond_to?(:error_char)] }
