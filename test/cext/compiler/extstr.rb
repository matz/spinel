require_relative "extstr"

def check
  ExtStr.strings.each do |s|
    p [s.bytes, s.encoding.to_s, s.frozen?]
  end
end

check
Encoding.default_external = Encoding::BINARY
check
Encoding.default_internal = Encoding::UTF_8
check
Encoding.default_external = Encoding::UTF_8
Encoding.default_internal = Encoding::BINARY
check
Encoding.default_internal = nil
Encoding.default_external = Encoding::US_ASCII
check
Encoding.default_external = Encoding::UTF_8
Encoding.default_internal = Encoding::US_ASCII
check
Encoding.default_internal = nil
ExtStr.strings.each { |s| p ExtStr.c_encoding(s) }
