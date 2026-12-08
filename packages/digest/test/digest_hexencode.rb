# Digest.hexencode is a module function of CRuby's digest extension: a
# String's bytes as lowercase hex, embedded NULs and multibyte characters
# included (#7241). aws-sigv4 calls it on a raw signature.
require "digest"

puts Digest.hexencode("")
puts Digest.hexencode("abc")
puts Digest.hexencode([0, 255, 0].pack("C*"))
puts Digest.hexencode("é")
puts Digest.hexencode(Digest::SHA256.digest("abc")) == Digest::SHA256.hexdigest("abc")

# CRuby converts the argument as a String: #to_str is taken, nil or an
# Integer is a TypeError.
class Hexish
  def to_str = "ab"
end
puts Digest.hexencode(Hexish.new)
[nil, 9001].each do |bad|
  begin
    Digest.hexencode(bad)
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end
