module A; end
module Z; end
class B; include A; end
class C < B; end
class Object
  def in?(o) = o.include?(self)
end
p A.in?(B)
p A.in?(C)
p Z.in?(B)
p 2.in?([1, 2, 3])
p "b".in?("abc")
begin
  B.include?(C)
rescue TypeError => e
  p e.message
end
begin
  p C.in?(B)
rescue TypeError => e
  p e.message
end
