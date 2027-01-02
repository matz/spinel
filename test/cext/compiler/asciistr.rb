require_relative "asciistr"
AsciiStr.make.each { |s, name, index| p [s.bytes, name, index] }

def show
  s = yield
  p [s.bytes, s.encoding.name]
rescue EncodingError => e
  p [e.class, e.message]
end

["ab", "a\xFF", "caf\xC3\xA9", "\xC3"].each do |bytes|
  show { AsciiStr.encode(bytes.dup.force_encoding("US-ASCII"), false) }
  show { AsciiStr.encode(bytes.dup.force_encoding("US-ASCII"), true) }
  show { AsciiStr.encode(bytes.dup, true) }
end

["US-ASCII", "UTF-8", "ASCII-8BIT"].each do |name|
  ["", "a", "\xFF"].each do |start|
    ["", "b", "\xFF"].each { |bytes| show { AsciiStr.append(start.dup.force_encoding(name), bytes) } }
  end
end
