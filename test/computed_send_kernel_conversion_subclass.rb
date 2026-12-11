# A send on self by a run-time name that may be a Kernel conversion
# (Integer, Float) whose class does not define it but a subclass does: the
# arm runs the subclass's def on its instances and Kernel's function on the
# others, its arguments spread or written out.
class Base
  def go(m, *args) = send(m, *args)
  def one(m, a) = send(m, a)
end
class Sub < Base
  def Integer(*a) = "Sub#Integer#{a.inspect}"
  def Float(a) = "Sub#Float(#{a})"
end

[Sub.new, Base.new].each do |o|
  p o.go(:Integer, "12")
  p o.go(:Integer, "ff", 16)
  p o.go(:Float, "1.5")
  p o.one(:Integer, "7")
  p o.one(:Float, "2.5")
end
p(begin; Base.new.go(:Integer); rescue ArgumentError => e; e.message; end)
p(begin; Base.new.go(:Integer, "1", 2, 3); rescue ArgumentError => e; e.message; end)
