# sub / gsub / sub! / gsub! with a String pattern and a replacement held as
# a value of more than one type: a Hash's value for each match, or a String.
z = [{"l" => "L"}][0]
p "hello".sub("l", z)
p "hello".gsub("l", z)
s = +"hello"
s.gsub!("l", z)
p s
t = +"hello"
t.sub!("l", z)
p t
y = {"l" => "M"}
p "hello".gsub("l", y)
y = [y][0]
w = [ARGV.empty? ? "R" : {"l" => "X"}][0]
p "hello".gsub("l", w)
p "a.b.c".gsub(".", {"." => "-"})
p "hello".gsub("l", [{"x" => "y"}][0])
