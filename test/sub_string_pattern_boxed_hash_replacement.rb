z = [{"l" => "L"}][0]
p "hello".sub("l", z) rescue p $!
s = +"hello"
s.gsub!("l", z) rescue p $!
p s
p "hello".gsub(/l/, z)
h = {"l" => "L"}
p "hello".gsub("l", h)
y = {"l" => "L"}
p "hello".gsub("l", y)
y = [y][0]
w = [{"x" => 1}, "Q"]
p "a.b.c".gsub(".", w[0])
p "a.b.c".gsub(".", w[1])
p "a.b".sub(".", [{"." => :dot}][0])
t = +"xyz"
p t.sub!("q", z)
p "hello".gsub("", [{"" => "-"}][0])
