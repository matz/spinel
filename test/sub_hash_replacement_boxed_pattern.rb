# sub / gsub (and the bang forms) with a Hash replacement and a pattern held
# in a value of more than one type: a Regexp matches by its engine, a String
# by its own text, and each match is looked up in the Hash.
re = [/o/, 2.5][0]
p "hello".sub(re, "o" => "0")
p "hello".gsub(re, "o" => "0")
p "hello world".gsub([/[eo]/, 1][0], "e" => "3", "o" => "0")
p "hello".gsub([/l/, 1][0], "x" => "y")
p "a.b.c".gsub([".", 1][0], "." => "-")
p "a.b.c".sub([".", 1][0], "." => "-")
p "hello".gsub(re, "o" => 0)
s = +"hello"
p s.sub!(re, "o" => "0"), s
t = +"hello"
p t.gsub!([/z/, 1][0], "z" => "y"), t
u = ["hello", 1][0]
p u.gsub(re, "o" => "0")
p u.sub([/l/, nil][0], "l" => "L")
begin
  "hello".sub([2.5, /o/][0], "o" => "0")
rescue TypeError => e
  p e.message
end
