# An empty Hash literal as the replacement of sub or gsub is a Hash: each
# match is looked up and, not found, removed.
p "<ab>".gsub(/a/, {})
p "<ab>".sub(/a/, {})
p "<ab>".gsub("a", {}), "<ab>".sub("a", ({}))
s = +"<ab>"
p s.gsub!(/a/, {}), s
s = +"<ab>"
p s.sub!("a", {}), s
t = +"<ab>"; u = t; u << ""
p t.gsub!("a", {}), u
x = ["<ab>", 1][ARGV.size]
p x.gsub(/a/, {}), x.sub("a", {})
p "<ab>".gsub(/(?<v>a)/, {}), "<ab>".gsub(/#{"a"}/, {})
p "aaa".gsub(/a/, {}), "abc".gsub("z", {}), $~
r = Regexp.new("a")
p "<ab>".gsub(r, {})
q = ["a", 1][ARGV.size]
p "<ab>".gsub(q, {})
class K; def gsub(a, h) = (h[a] = 1; h); end
p K.new.gsub(:z, {})
