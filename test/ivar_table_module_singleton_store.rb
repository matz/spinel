# A module's own singleton method writes the module object's ivar, not an
# instance's: its store of a String row into an ivar of the same name is
# no store into a class's dispatch table, which still reads as an Integer.
module Log
  def self.setup = @t = ["a", "b"]
  def self.t = @t
end
Log.setup
class Tab
  def initialize
    @t = [nil, nil]
    @t[0] = method(:a)
  end
  def a(x) = x + 1
  def g(j) = @t[0][j]
end
s = 0
1000.times { |i| s += Tab.new.g(i) }
p s, Log.t
