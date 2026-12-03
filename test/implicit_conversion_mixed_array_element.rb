# An object with #to_int or #to_str read out of an Array that also holds
# another kind is converted the way CRuby converts it: as an index, a
# join separator, and a sub / gsub / scan pattern.
class Idx
  def to_int = 1
end

class Sep
  def to_str = "b"
end

class Plain
end

b = [0, Idx.new][1]
a = [10, 20, 30]
p a[b]
p a[b, 1]
p a.at(b)
p a.cycle(b).to_a
a[b] = 7
p a

x = [0, Sep.new][1]
p ["a", "c"].join(x)
p [1, 2].join(x)
p [1, [2, 3]].join(x)
p "abc".sub(x, "z")
p "abcb".gsub(x, "z")
p "abcb".scan(x)
p "abcb".gsub(x) { |m| m.upcase }
p "abcb".sub(x) { |m| m.upcase }
s = +"abcb"
p s.sub!(x, "y")
p s.gsub!(x, "y")
p s
"abcb".scan(x) { |m| p m }
p "abcb".gsub(x).to_a

n = [0, nil][1]
p ["a", "c"].join(n)

y = [0, Plain.new][1]
begin
  ["a", "c"].join(y)
rescue TypeError => e
  p e.class
end
begin
  "abc".sub(y, "z")
rescue TypeError => e
  p e.message
end
begin
  "abc".gsub(y) { |m| m }
rescue TypeError => e
  p e.message
end
begin
  "abc".scan(y)
rescue TypeError => e
  p e.message
end
i = [0, Plain.new][0]
begin
  ["a", "c"].join(i)
rescue TypeError => e
  p e.message
end
