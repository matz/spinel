class Len
  def initialize(a) = @a = a
  def to_int = (puts "index"; @a.freeze; 1)
end

class R
  def to_ary = (puts "first"; [:a, :b])
end

def write(v)
  a = [0, :end]
  a[Len.new(a), Len.new(a)] = v
rescue FrozenError
  puts "frozen"
end

v = R.new
write(v)
class R
  def to_ary = (puts "second"; [:c, :d])
end
write(v)
