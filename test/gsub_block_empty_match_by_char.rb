# An empty String pattern with a block matches between characters, not
# between the bytes of a multibyte one, as the replacement form does.
s = "日a"
p s.gsub("") { "!" }
p s.gsub("") { |m| m + "!" }
t = s.dup
t.gsub!("") { "!" }
p t
p s.gsub(//) { "!" }
p s.gsub(/x*/) { "!" }
p s.sub("") { "!" }
# a binary String steps byte by byte
p s.b.gsub("") { "!" }
# a boxed receiver
[["日a", ""], [1, 2]].each do |(x, e)|
  next unless x.is_a?(String)
  p x.gsub("") { "!" }
  p x.gsub(e) { "!" }
end
# each with a block on a blockless gsub's Enumerator held in a boxed slot
e = s.gsub("")
e = :sym if ARGV.size > 99
p e.each { "!" }
u = s.dup
g = u.gsub!("")
g = :sym if ARGV.size > 99
p g.each { "!" }
p u
