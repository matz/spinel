# A method that forwards its anonymous `*` and `**` (and `&`) into a builtin of
# its own name.
class Gs
  def gsub(*, **)
    (+"foo").gsub(*, **)
  end
  def sub(*, **, &)
    (+"foo").sub(*, **, &)
  end
  def center(*, **) = "ab".center(*, **)
  def each_gsub(*, **) = [1].map { "fee".gsub(*, **) }
end
class Kw
  def gsub(*a, **k) = [a, k]
  def sub(*a, **k, &b) = [a, k, b ? b.call : nil]
end
class Fw
  def initialize(t) = @t = t
  def gsub(*, **) = @t.gsub(*, **)
  def sub(*, **, &) = @t.sub(*, **, &)
end
g = Gs.new
p g.gsub("o", "0"), g.gsub(/o/, "1")
p g.sub("o", "0"), g.sub("o") { |m| m.upcase }
p g.center(6), g.center(6, "*")
p g.each_gsub("e", "o")
begin
  g.gsub("o", "0", x: 1)
rescue ArgumentError => e
  p e.message
end
p Fw.new(Kw.new).gsub(1, 2, x: 3)
p Fw.new(Kw.new).sub(1, y: 2) { 7 }
p Fw.new(+"foo").gsub("o", "0")

class Dg
  def dig(*, **) = { a: { b: 1 } }.dig(*, **)
end
p Dg.new.dig(:a, :b), Dg.new.dig(:a)
