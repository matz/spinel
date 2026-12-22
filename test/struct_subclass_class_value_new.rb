# k.new over a Struct class and its subclasses, with a Class value
Base = Struct.new(:a, :b)
class C1 < Base; end
class C2 < Base; def other = :o; end
class C3 < C1; end
[C1, C2, C3, Base].each do |k|
  x = k.new(1, 2)
  p [k, x.a, x.b, x.to_a]
  y = k.new(3)
  p [k, y.a, y.b]
end

KW = Struct.new(:x, :y, keyword_init: true)
class K1 < KW; end
[K1, KW].each do |k|
  z = k.new(x: 1, y: 2)
  p [k, z.x, z.y]
end

[C1, C2].each do |k|
  w = k[5, 6]
  p [k, w.a, w.b]
end

# a subclass that aliases members, in a Class-value loop
AB = Struct.new(:a, :b) do
  def other = :o
end
class AC < AB; alias_method :a, :b; alias_method :b, :other; end
[AC, AB].each do |k|
  x = k.new(1, 2)
  p [k, x.b, x.to_a]
end

# a Class-value new over subclasses that define or alias a member name
MB = Struct.new(:a, :b)
class MB1 < MB; alias_method :b, :a; end
class MB2 < MB; def b = 22; end
class MB3 < MB; def e2x = 33; alias_method :b, :e2x; end
[MB1, MB2, MB3].each { |k| x = k.new(1, 2); p x.b }
