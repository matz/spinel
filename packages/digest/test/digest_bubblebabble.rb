# Digest.bubblebabble, CRuby's ext/digest/bubblebabble: the Bubble Babble
# encoding of a String's bytes, odd and even lengths, plus the
# Digest::Class and Digest::Instance spellings over a digest.
require "digest/bubblebabble"
require "digest/md5"
require "digest/sha2"

["", "x", "foo", "bar", "1234567890", "\xFF\x00\x80".b].each do |s|
  puts Digest.bubblebabble(s)
end

class Strish
  def to_str = "foo"
end
puts Digest.bubblebabble(Strish.new)

[nil, 9001].each do |bad|
  begin
    Digest.bubblebabble(bad)
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end

puts Digest::MD5.bubblebabble("abc")
puts Digest::SHA256.new.update("x").bubblebabble
