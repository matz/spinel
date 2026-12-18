# gsub! and sub! on a String read out of a mixed Array answer the String
# where the pattern matched, even when the replacement leaves the text as it
# was, and nil only where nothing matched; so do a Hash replacement's
# forms on a String of one type.
s = +"cats"
x = [s, []][0]
p x.gsub!(/a/) { |m| m }, s
p x.gsub!("t") { |m| m }
p x.sub!(/s$/, "s")
p x.sub!("c") { "c" }
p x.gsub!(/a/, "a" => "a")
p x.gsub!(/z/) { |m| m }
p x.sub!("q", "q")
p x.gsub!(/a/, "o"), s
t = +"dogs"
p t.gsub!(/o/, "o" => "o"), t.sub!(/g/, "g" => "g"), t.gsub!("s", "s" => "s"), t.sub!("d", "d" => "d")
p t.gsub!(/z/, "z" => "y"), t.sub!("q", "q" => "q")
