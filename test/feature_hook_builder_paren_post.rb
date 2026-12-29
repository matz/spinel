# Hooks whose default holds a value in parentheses, or that take the class in a lone post parameter
module M1
  def self.append_features(base, args = (nil)) = super(base, *args)
  def f = :m1
end
K1 = Class.new { include M1 }
p K1.new.f
module M2
  def self.append_features(base, args = ([base])) = super(*args)
  def f = :m2
end
K2 = Class.new { include M2 }
p K2.new.f
module M3
  def self.append_features(*rest, base) = super
  def f = :m3
end
K3 = Class.new { include M3 }
p K3.new.f
module M4
  def self.append_features(*rest, base) = super(base)
  def f = :m4
end
K4 = Struct.new(:a) { include M4 }
p K4.new(1).f
module M5
  def self.append_features(*, base) = super
  def f = :m5
end
K5 = Class.new { include M5 }
p K5.new.f
