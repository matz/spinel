# A value that may be nil written to a constant nothing reads, of a class opened further down.
def pos(x) = x > 0 ? 1 : nil
v = pos(1)
w = pos(0)
begin
  Later::SIZE = v
rescue NameError => e
  puts e.message
end
set = -> { Later::KEPT = w; 3 }
class Later; end
p set.call, v
