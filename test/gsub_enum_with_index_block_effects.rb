# with_index on a gsub or gsub! Enumerator runs each block before the search
# for the next match, so a block's writes to its own value, to the pattern
# and to the receiver have CRuby's effect.

# a String the block returns again has, for each match, the bytes it had then
buf = +""
p "aa".gsub(/a/).with_index { |m, i| buf.replace(i.to_s); buf }
buf = +""
p "abab".gsub("b").with_index(5) { |m, i| buf.replace(i.to_s); buf }
buf = +"x"
p "a-a-a".gsub(/a/).with_index { |m, i| buf << "y"; buf }
p buf

# a String pattern is read at each search
pat = +"a"
p "aba".gsub(pat).with_index { |m, i| pat.replace("b"); i.to_s }
p pat
pat = +"ab"
p "abcabc".gsub(pat).with_index { |m, i| pat << "c"; i.to_s }
pat = +"a"
p "aaa".gsub(pat).with_index { |m, i| pat.replace("zz"); i.to_s }
pat = +"a"
stored = "aba".gsub(pat)
p stored.with_index { |m, i| pat.replace("b") if i == 0; i.to_s }
p stored.with_index { |m, i| i.to_s }

# a block that changes the receiver raises
def run
  yield
rescue RuntimeError => e
  p [e.class, e.message]
end
s = +"aa"
run { p s.gsub!(/a/).with_index { |m, i| s << "z" if i == 0; i.to_s } }
p s
s = +"aa"
run { p s.gsub!(/a/).with_index { |m, i| s << "z" if i == 1; i.to_s } }
p s
s = +"aa"
run { p s.gsub!("a").with_index { |m, i| s << "z"; i.to_s } }
p s
s = +"aa"
run { p s.gsub(/a/).with_index { |m, i| s << "a" if i == 0; i.to_s } }
p s
s = +"aaaa"
run { p s.gsub(/a/).with_index { |m, i| s.replace("b") if i == 0; i.to_s } }
p s
calls = 0
s = +"aaa"
run { s.gsub!(/a/).with_index { |m, i| calls += 1; s.clear; "x" } }
p calls, s

# a write of the receiver in place, with the byte length unchanged, is read
# by the next search
s = +"aa"
p s.gsub!(/a/).with_index { |m, i| s.setbyte(1, 98) if i == 0; i.to_s }
p s
s = +"aa"
p s.gsub(/a/).with_index { |m, i| s.setbyte(1, 98) if i == 0; i.to_s }
s = +"aaa"
p s.gsub("a").with_index { |m, i| s.setbyte(2, 98) if i == 0; i.to_s }
s = +"aa"
p s.gsub!("a").with_index { |m, i| s.replace("bb") if i == 1; i.to_s }
p s
s = +"abc"
p s.gsub(/./).with_index { |m, i| s.setbyte(2, 120) if i == 0; $~[0] + $~.post_match }
s = +("a" * 600)
p s.gsub(/a/).with_index { |m, i| s.setbyte(5, 98) if i == 0; "x" }[0, 8]

# ...and raises for a subject past the size CRuby embeds
s = +("a" * 700)
run { p s.gsub(/a/).with_index { |m, i| s.setbyte(5, 98) if i == 0; "x" } }
p s[4, 3]
[615, 616].each do |n|
  s = +("a" * n)
  run { p s.gsub(/a/).with_index { |m, i| s.setbyte(5, 98) if i == 0; "x" }[3, 4] }
end
s = +("a" * 2000)
run { p s.gsub!("a").with_index { |m, i| s.setbyte(5, 98) if i == 3; "x" } }
s = +("a" * 2000)
run { p s.gsub("a").with_index { |m, i| s.replace("b" * 2000) if i == 1; "x" } }
s = +("ab" * 1000)
p s.gsub(/a/).with_index { |m, i| s.length; s.getbyte(0); "" }.size

# a String pattern is the block's first argument
pat = +"ab"
p "abcabc".gsub(pat).with_index { |m, i| pat << "c"; m + i.to_s }
pat = +"b"
p "abab".gsub(pat).with_index { |m, i| m.equal?(pat) }
p "abab".gsub("b").with_index { |m, i| m.frozen? }
p "abab".gsub(pat).with_index { |m, i| m.frozen? }
p "abab".gsub(/b/).with_index { |m, i| m.equal?(pat) }

# another String changed in the block leaves the walk alone
other = +"aa"
s = +"aa"
p s.gsub!(/a/).with_index { |m, i| other << "z"; i.to_s }
p s, other

# break leaves the receiver of a gsub! as it was
s = +"aaa"
p s.gsub!(/a/).with_index { |m, i| break i if i == 1; "x" }
p s

# a long subject with a match at each byte, read through the match variables
big = +("ab" * 20_000)
r = big.gsub(/a/).with_index { |m, i| $~[0] == "a" ? "" : "?" }
p r.size, r[0, 4]
