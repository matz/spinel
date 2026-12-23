# `<<` on a Struct or Data class, through its constant or a local: the
# class's own method (NoMethodError, or a `self.<<` it defines), not a push
# that makes the constant an Array
Row = Struct.new(:value)
k = Row
k << [nil] if ARGV.size > 99
p k.new(2)
begin
  k << 1
rescue NoMethodError => e
  p e.class
end
begin
  Row << 1
rescue NoMethodError => e
  p e.class
end
Acc = Struct.new(:v) do
  def self.<<(x) = x * 2
end
p(Acc << 3)
P2 = Data.define(:q)
w = P2
w << 1 if ARGV.size > 99
p w.new(q: 4).q
