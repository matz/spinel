# A gsub!'s or a map!'s Enumerator held in a local (or a sequence), walked by
# with_index or each_with_index as a statement: the block's values are written back
s = +"aaa"
e = s.gsub!(/a/)
e.with_index { |m, i| "x" }
p s
s = +"aaa"
e = s.gsub!(/a/)
e.each_with_index { |m, i| "y" }
p s
s = +"aaa"
e = s.gsub!("a")
e.with_index(1) { |m, i| i.to_s }
p s
s = +"aaa"
(0; s.gsub!(/a/)).with_index { |m, i| "z" }
p s
a = [1, 2]
f = a.map!
f.with_index { |x, i| x * 10 }
p a
a = [1, 2]
f = a.map!
f.each_with_index { |x, i| x + i }
p a
a = [1, 2, 3]
f = a.select!
f.with_index { |x, i| i != 1 }
p a
s = +"aaa"
e = s.gsub!(/a/)
begin
  e.with_index { |m, i| s << "b"; "x" }
rescue => ex
  p ex.class, ex.message
end
q = [3, 4].each
q.with_index { |x, i| p [x, i] }
s = +"aaa"
s.gsub!(/a/).each_with_index { |m, i| "v" }
p s
