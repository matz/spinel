out = []
a = "a;b".split(";")
a.map! { |x| x << "!"; out << x; x }
p out   # ["a!", "b!"]
p a     # ["a!", "b!"]
