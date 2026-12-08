require "securerandom"

# alphanumeric(n, chars:) draws n elements of the given Array, and nil for n
# is the default 16 (ActiveSupport's base58, base36 and base32 call it so).
module SecureRandom
  BASE58 = ("0".."9").to_a + ("A".."Z").to_a + ("a".."z").to_a - ["0", "O", "I", "l"]

  def self.base58(n = 16)
    alphanumeric(n, chars: BASE58)
  end
end

s = SecureRandom.base58
puts s.length
puts s.match?(/\A[1-9A-HJ-NP-Za-km-z]+\z/)
puts SecureRandom.base58(24).length
puts SecureRandom.base58(nil).length
puts SecureRandom.alphanumeric(nil).length
puts SecureRandom.alphanumeric(nil).match?(/\A[A-Za-z0-9]{16}\z/)

hex = SecureRandom.alphanumeric(40, chars: %w[a b c d e f])
puts hex.length
puts hex.delete("abcdef").empty?
puts SecureRandom.alphanumeric(chars: %w[x y]).length
puts SecureRandom.alphanumeric(0, chars: %w[x y]).inspect
puts SecureRandom.alphanumeric(-1, chars: %w[x y]).inspect
# an element longer than one character adds all of it
puts SecureRandom.alphanumeric(3, chars: %w[ab cd]).length

# a non-String element is appended as its text
puts SecureRandom.alphanumeric(4, chars: [7, 7]).inspect
puts SecureRandom.alphanumeric(6, chars: [10, 20]).length

# every element is reachable, and two draws differ
seen = {}
200.times { SecureRandom.alphanumeric(16, chars: SecureRandom::BASE58).each_char { |ch| seen[ch] = true } }
puts seen.size
puts SecureRandom.base58 != SecureRandom.base58

# chars: nil and a String raise as in CRuby; a Float n draws floor(n)
begin
  SecureRandom.alphanumeric(5, chars: nil)
rescue NoMethodError => e
  puts e.name
end
begin
  SecureRandom.alphanumeric(5, chars: "abc")
rescue NoMethodError => e
  puts e.name
end
puts SecureRandom.alphanumeric(3.7, chars: %w[x y]).length
