# spinel: int64
# A builtin's own method the program redefines, given a block it never runs,
# answers what the redefinition does.
class String
  def strip! = +"other"
  def between?(a, b) = :str_between
  def decorate = self << "!"
end
s = +"a "
p s.strip!, s.strip! { |*| break 9 }
p "b".between?("a", "c") { |*| break 9 }
class Three < String
end
t = Three.new("abc")
p t.decorate.equal?(t) { }
class Hash
  def store(k, v) = :store
end
h = { a: 1 }
p h.store(:b, 2) { |*| break 9 }, h
class Range
  def each
    yield 4, 5
  end
end
begin
  p (1..3).first(1 << 62) { |*| break 9 }
rescue ArgumentError => e
  p e.class
end
