# with_index on a gsub or gsub! Enumerator returns the substitution
p "aaa".gsub(/a/).with_index { |m, i| i.to_s }
p "aaa".gsub(/a/).with_index(1) { |m, i| i.to_s }
p "a-b-c".gsub("-").with_index { |m, i| "<#{m}#{i}>" }
p "abc".gsub(/z/).with_index { |m, i| i.to_s }
p "abc".gsub(/b/).with_index { |m, i| i }
e = "x1y22".gsub(/\d+/)
p e.with_index(10) { |m, i| (m.to_i + i).to_s }
p e.with_index { |m, i| nil }
s = +"hello"
p s.gsub!(/l/).with_index { |m, i| i.to_s }
p s
t = +"hello"
p t.gsub!(/z/).with_index { |m, i| i.to_s }
p t
p "aaa".gsub(/a/).map(&:upcase)
p "aXa".gsub(/a/).each { |m| m.upcase }
p "éa".gsub(/./).with_index { |m, i| m * (i + 1) }
p "ab".gsub(//).with_index { |m, i| i.to_s }
def number(str, re) = str.gsub(re).with_index(1) { |m, i| "#{i}:#{m}" }
p number("a b c", /\w/)
p number("a b c", " ")
def tail(s) = s.gsub(/a/).with_index { |m, i| i.to_s }
p tail("aba")
def tail_bang(s) = s.gsub!(/a/).with_index { |m, i| i.to_s }
u = +"aba"
p tail_bang(u), u
"aba".gsub(/a/).with_index { |m, i| print i }
puts

# the match variables in the block are those of the block's own match
p "a1b2".gsub(/\d/).with_index { |m, i| $~[0] * 2 }
p "ab".gsub(/(a)|(b)/).with_index { |m, i| [$1, $2].inspect }
p "a1b2".gsub("1").with_index { |m, i| $~[0] * 2 + $` }
p "abc".gsub(//).with_index { |m, i| $~.begin(0).to_s }
stored = "a1b2".gsub(/(\d)/)
p stored.with_index(1) { |m, i| $1 + i.to_s }
def gsub_tail_regs(s) = s.gsub(/(\d)/).with_index(5) { |m, i| $1 + i.to_s }
p gsub_tail_regs("a1b2")

# ...and after the call, those of the last match (nil for none)
kept = "a1b2".gsub(/\d/).with_index { |m, i| "x" =~ /x/; m }
p $~, kept
"abc".gsub(/z/).with_index { |m, i| m }
p $~

# the statement form
"a1b2".gsub(/\d/).with_index { |m, i| p [$~[0], $`, i] }
p $~
bang = +"a1b2"
bang.gsub!(/\d/).with_index { |m, i| $~[0] + i.to_s }
p bang
