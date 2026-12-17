# with_object (and each_with_object) with a block on a blockless gsub! or
# gsub Enumerator: the block's values replace the matches, the call answers
# the memo, a break leaves the String as it was, and a block that changes
# the String raises "string modified".
s = +"aaa"
e = s.gsub!(/a/)
e.with_object([]) { |m, o| "x" }
p s
s = +"abab"
r = s.gsub!("b").each_with_object([]) { |m, o| o << m; "B#{o.size}" }
p s, r
s = +"abc"
x = (0; s.gsub!(/[a-c]/)).with_object({}) { |m, h| h[m] = m.ord; m.upcase }
p s, x
t = "hello"
y = t.gsub(/l/).with_object([]) { |m, o| o << m; "L" }
p t, y
s = +"aaa"
s.gsub!(/a/).with_object([]) { |m, o| break if o.size > 0; o << m; "x" }
p s
begin
  s = +"aaa"
  e = s.gsub!(/a/)
  e.with_object([]) { |m, o| s << "b"; "x" }
  p s
rescue RuntimeError => ex
  p ex.message
end
