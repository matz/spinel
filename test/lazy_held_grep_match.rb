# A held Lazy's grep where the method around it reads what the match left: it raises, and any other grep there reads it.
# spinel: not-cruby
def marks(a) = a.grep(/a(.)/) { $1 }
def held(l) = l.lazy.map { |x| x }
def plain(a) = held(a).grep(/a/).map { |x| x.upcase }.to_a
p marks(["ab", "c", "ad"]), plain(["ab", "c"])
begin
  p held(["ab", "c"]).grep(/a(.)/) { $1 }.to_a
rescue NotImplementedError => e
  puts e.message
end
begin
  p held(["ab", "c"])&.grep_v(/a(.)/) { $1 }.to_a
rescue NotImplementedError => e
  puts e.message
end
