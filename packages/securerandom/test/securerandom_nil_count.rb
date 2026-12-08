# A nil count is the default 16 bytes, as CRuby's Random::Formatter takes
# it: random_bytes, hex, base64 and urlsafe_base64 alike.
require "securerandom"

puts SecureRandom.random_bytes(nil).bytesize
puts SecureRandom.hex(nil).size
puts SecureRandom.base64(nil).size
puts SecureRandom.urlsafe_base64(nil).size
puts SecureRandom.random_bytes(3).bytesize
