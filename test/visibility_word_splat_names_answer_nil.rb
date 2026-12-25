class K
  def a = 1
  def c = 3
  def self.priv2(*n) = private(*n)
end
p K.priv2(:c)
p K.priv2(:c, :a)
