# sub and gsub with a Hash match a binary String byte by byte, as their other
# forms do: two bytes that are a character in UTF-8 were one match, which the
# Hash has no key for, and the text was dropped without an error.
TABLE = { "\xC3".b => "[C3]", "\xA9".b => "[A9]", "\xFF".b => "[FF]" }
s = "a\xC3\xA9\xFFz".b
puts s.gsub(/[^a-z]/n, TABLE), s.sub(/[^a-z]/n, TABLE).inspect
puts s.gsub(/[^a-z]/n) { |c| TABLE[c].to_s }

# values of more than one type
mixed = { "\xC3".b => 1, "\xA9".b => :two, "\xFF".b => nil }
puts s.gsub(/[^a-z]/n, mixed), s.sub(/[^a-z]/n, mixed).inspect

# a default answers for each byte
dots = Hash.new(".")
puts s.gsub(/[^a-z]/n, dots)

t = "\xE3\x81\x82".b
t.gsub!(/./mn, Hash.new { |_, k| k.bytesize.to_s })
puts t
u = "\xC3\xA9".b
u.sub!(/./mn, TABLE)
p u

# a String whose encoding is UTF-8 still goes by characters
puts "a\u00E9z".gsub(/[^a-z]/, { "\u00E9" => "e" })
puts "a\u00E9z".sub(/[^a-z]/, { "\u00E9" => "e" })
