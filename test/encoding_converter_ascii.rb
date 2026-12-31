# Only encodings with an ASCII-compatible counterpart return an encoding.
Encoding.list.each do |enc|
  compat = Encoding::Converter.asciicompat_encoding(enc)
  p [enc.name, compat.name] if compat
end
%w[utf-16le ISO-2022-JP CP50221 UTF-8 BINARY unknown internal].each do |name|
  p Encoding::Converter.asciicompat_encoding(name)&.name
end
p Encoding::Converter::PARTIAL_INPUT
p Encoding::Converter::INVALID_REPLACE
begin
  Encoding::Converter.asciicompat_encoding(:UTF_8)
rescue TypeError => e
  puts e.message
end
begin
  Encoding::Converter.asciicompat_encoding("UTF-16\0LE")
rescue ArgumentError => e
  puts e.message
end

class EncodingName
  def to_str = "utf-32"
end
C = Encoding::Converter
p C.constants.sort.map { |key| [key, C.const_get(key)] }
p C.asciicompat_encoding(EncodingName.new)
