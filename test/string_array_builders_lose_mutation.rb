a = "a a".scan(/(a)/).flatten
a.each { |s| s << "!" }
p a
b = "aa".each_char.to_a
b[0] << "!"
p b
c = "xx".match(/(?<k>x)/).named_captures.values
c[0] << "?"
p c
