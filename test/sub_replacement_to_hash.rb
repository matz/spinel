# The replacement of sub and gsub is asked for #to_hash before #to_str: a Hash looks each match up.
class H; def to_hash = { "b" => "e", "a" => 1 }; end
class T; def to_str = "Q"; end
class Both; def to_str = "s"; def to_hash = { "b" => "h" }; end
class N; end
def t; p yield; rescue TypeError, ArgumentError => e; puts "#{e.class}: #{e.message}"; end
h = H.new
t { "abz".sub(/b/, H.new) }
t { "abzb".gsub(/[ab]/, h) }
t { "abz".sub("b", h) }
t { s = +"abz"; s.sub!(/b/, h); s }
t { s = +"abzb"; s.gsub!(/b/, h); s }
t { "abz".sub(/b/, T.new) }
t { "abz".sub(/b/, Both.new) }
t { "abz".sub(/b/, N.new) }
t { "abz".gsub(/b/, N.new) }
x = [H.new, "k", T.new, { "b" => "w" }, nil, 3]
x.each { |v| t { "abz".sub(/b/, v) } }
x.each { |v| t { "abzb".gsub(/b/, v) } }
class BadH; def to_hash = 3; end
t { "abz".sub(/b/, BadH.new) }
t { "abz".sub(/b/, :sym) }

class P; def to_str = "p"; end
class Q < P; def to_hash = { "b" => +"q", :b => 1 }; end
def f(s, o) = s.sub("b", o)
puts f("abz", P.new), f("abz", Q.new)
def g(s, o) = s.gsub(/[bz]/, o)
puts g("abz", P.new), g("abz", Q.new)
pat = [/b/, "b"][ARGV.size]
puts "abz".sub(pat, Q.new), "abz".gsub("b", Q.new)
re = /#{"b"}/
puts "abz".sub(re, Q.new), "abzb".gsub(re, Q.new)
z = ["abz", 1][ARGV.size]
puts z.sub(/b/, Q.new), z.gsub("b", Q.new), z.sub(re, Q.new)
class D; def to_hash = Hash.new { |h, k| k.upcase }; end
puts "abz".gsub(/[ab]/, D.new)
class I; def to_hash = nil; def to_str = "i"; end
puts "abz".gsub(/[ab]/, I.new)
"abz".sub(/b/, D.new); p $~[0]
class R; def initialize(h) = @h = h; attr_reader :h; alias to_hash h; end
puts "abz".sub(/b/, R.new({ "b" => :s }))
"abz".sub(D.new, D.new) rescue p $!
