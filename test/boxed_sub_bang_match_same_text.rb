# gsub! and sub! on a String read out of a mixed Array answer the String
# when a match was replaced by the same text, and nil only when nothing
# matched, as on a typed String.
s = +"cats"
x = [s, []][0]
p x.gsub!(/a/) { |m| m }, s
p x.sub!(/a/) { |m| m }
p x.gsub!(/a/, "a")
p x.sub!("t", "t")
p x.gsub!(/z/) { |m| m }
p x.sub!(/z/, "z")
p x.gsub!(/a/) { |m| m.sub(/q/, "") }
p x.gsub!(/a/) { |m| m.upcase }
p s
y = [+"dog", 1][0]
puts(y.gsub!(/o/, "o") ? "matched" : "nothing")
puts(y.gsub!(/x/, "x") ? "matched" : "nothing")
