s = +"héllo"
p s.encode("US-ASCII", undef: :replace)
t = +"héllo"
p((t.encode!("US-ASCII", undef: :replace) rescue $!))
p t
