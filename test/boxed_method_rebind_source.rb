class A
  def f = :a
end
class B
  def f = :b
end
[A.new, B.new].each do |v|
  m = v.method(:f)
  u = m.unbind
  n = u.bind(v)
  p m.source_location&.last, u.source_location&.last, n.source_location&.last, n.call
end
