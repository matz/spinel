# a program's own Range#sum answers a call whose block may leave, on a receiver that is a Range or not
class Range
  def sum = [:own, first]
end
[1..3, [], [4, 5]].each { |r| p r.sum { break :stop } }
[1..3, [4, 5]].each { |r| p r.sum }
p((2..3).sum { break :stop })
