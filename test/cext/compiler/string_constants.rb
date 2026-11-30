require_relative 'string_constants'

[CextStringConstants::PREFIX, CextStringConstants::ACCENTED, CextStringConstants::BYTES].each do |s|
  p [s, s.encoding.to_s, s.bytesize, s.length, s.frozen?]
end
p CextStringConstants::PREFIX + "abc"
