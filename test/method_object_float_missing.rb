# method(:m) of a name Float lacks is a NameError
def t
  p yield
rescue NameError => e
  puts e.message
end
x = 2.5
t { 1.5.method(:zzz) }
t { x.method(:zzz) }
t { (x * 2).method(:zzz).call }
t { 1.5.public_method(:zzz) }
t { [1.5].map { |f| f.method(:zzz) } }
t { def of(f) = f.method(:zzz); of(x) }
t { x.method(:floor).call }
