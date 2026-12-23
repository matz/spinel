# An Array index read by a class method or an attribute reader of a variable that held an Integer, then a Range.
class K
  def self.put = @r = (1..2)
  def self.int = @r = 1
  def self.get = @r
end
K.int
p [10, 20, 30, 40][K.get]
K.put
p [10, 20, 30, 40][K.get]

class V
  attr_reader :r
  def put = @r = (1..2)
  def int = @r = 1
end
v = V.new
v.int
p [10, 20, 30, 40][v.r]
v.put
p [10, 20, 30, 40][v.r]
a = [1, 2, 3, 4]
a[v.r] = [9]
p a
p a.slice!(K.get)
