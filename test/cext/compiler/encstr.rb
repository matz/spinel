require_relative "encstr"

["café\0tail", ""].each do |input|
  text, binary = EncStr.strings(input)
  p [text, text.encoding.name, text.frozen?]
  p [binary.bytes, binary.encoding.name, binary.frozen?]
end
