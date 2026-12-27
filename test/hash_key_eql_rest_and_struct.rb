# An eql? taking *args compares hash keys, and so does the eql? of a Struct or
# Data class that keeps its member-wise hash.
class C
  def eql?(*a) = a.size == 1
  def hash = 1
end
class D
  def eql?(*) = false
  def hash = 1
end
class E
  def eql?(o, *r) = r.empty?
  def hash = 1
end
p [C.new, C.new].uniq.size
p [D.new, D.new].uniq.size
p [E.new, E.new].uniq.size
p({C.new => 1}[C.new])
T = Struct.new(:a) do
  def eql?(o) = true
end
U = Data.define(:a) do
  def eql?(o) = o.a == a
end
V = Struct.new(:a) do
  def eql?(o) = false
end
class W < Struct.new(:a)
  def eql?(o) = true
end
p [T.new(1), T.new(1)].uniq.size
p [T.new(1), T.new(2)].uniq.size
p [U.new(a: 1), U.new(a: 1)].uniq.size
p [V.new(1), V.new(1)].uniq.size
p [W.new([1]), W.new([1])].uniq.size
p({T.new(1) => 5}[T.new(1)])
p T.new(1).hash == T.new(1).hash
X = Struct.new(:a) do
  def eql? = true
end
begin
  [X.new(1), X.new(1)].uniq
rescue ArgumentError => e
  puts e.message
end
p [X.new(1), X.new(2)].uniq.size
