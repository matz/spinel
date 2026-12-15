# A class body in a loop reopens the class at a point the record cannot
# order against an implied call: the call takes the entry over the
# versions, as the explicit call does, and runs the one live on each pass.

class Pt
  def to_ary = [1, 2]
end
o = Pt.new
r = []
3.times do |i|
  a, b = o
  r << a + b
  [o].each { |(x, y)| r << x * y }
  r << o.to_ary.sum
  if i == 0
    class Pt
      def to_ary = [5, 6]
    end
  end
end
p r
