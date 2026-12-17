# A table of Method objects in an ivar, read with [] and called: a method
# that may answer a String is no Integer read.
class T
  def initialize = @t = [method(:double)]
  def double(a) = ARGV.empty? ? a * 2 : "s"
  def get = @t[0][4]
  def get2 = @t.first[4]
  def get3 = @t[0].(4)
end
t = T.new
p t.get, t.get2, t.get3
class U
  def initialize
    @t = [method(:inc), method(:dbl)]
    @t[1] = method(:name_of)
  end
  def inc(a) = a + 1
  def dbl(a) = a * 2
  def name_of(a) = "n#{a}"
  def run(i, v) = @t[i][v]
end
u = U.new
p u.run(0, 3), u.run(1, 3)
