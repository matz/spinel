# Process.argv0 is a frozen String with the bytes of argv[0]
a = Process.argv0
p a.frozen?
begin
  a << "x"
rescue FrozenError => e
  p e.class
end
p a.dup.frozen?
p a.bytesize == a.b.size
p a == $0
p Process.argv0.hash == a.hash
