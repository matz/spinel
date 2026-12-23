# A String with an interpolated part is its own object, not a frozen literal,
# even where the part adds nothing.
s = "#{}"
p s.frozen?
s << "z"
p s
t = "a#{}b"
p t.frozen?
t << "c"
p t
u = "#{"lit"}"
p u.frozen?
u << "!"
p u
v = "x#{'y'}z#{"w"}"
v << "?"
p v
w = "a" "b"
p w.frozen?
def f = "#{}"
a = f
a << "1"
p f, a, f.equal?(f)
p "#{nil}".frozen?, "#{()}".frozen?, "#{:a}".frozen?, "#{1}".frozen?
h = {"#{}" => 1}
p h.keys[0].frozen?, h
3.times { |i| q = "#{}"; q << i.to_s; p q }
p "é#{}".encoding, "#{}é" << "ü"
p :"#{}", :"a#{}", "#{}".to_sym
