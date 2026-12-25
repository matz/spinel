# Hash.new as the replacement of sub or gsub is a Hash: each match is looked
# up in the Hash.
p "<ab>".gsub("a", Hash.new)
p "<ab>".sub("a", (Hash.new))
p "<ab>".gsub(/a/, Hash.new)
s = +"<ab>"
p s.gsub!("a", Hash.new), s
s = +"<ab>"
p s.sub!("a", Hash.new("z")), s
p "<ab>".gsub("a", Hash.new("y")), "<ab>".sub(/a/, Hash.new { |_, k| k.upcase })
p "<ab>".gsub("a", Hash.new { |_, k| k * 2 })
x = ["<ab>", 1][ARGV.size]
p x.gsub("a", Hash.new), x.sub(/a/, Hash.new)
p "<ab>".gsub("a", ::Hash.new)
