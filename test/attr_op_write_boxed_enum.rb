# `x.row += 2` last in the block of an each whose receiver can be an
# Enumerator: the generator's y.yield answers the assigned value
class Win
  attr_accessor :row
end
w = Win.new
w.row = 1
e = Enumerator.new { |y| p y.yield(w); p y.yield(w); :done }

def up(ws)
  ws.each { |x| x.row += 2 }
  1
end
up([[w], 1][0])
p w.row
up([e, 1][0])
p w.row

def up_value(ws) = ws.each { |x| x.row += 2 }
p up_value([[w], 1][0]).size
p up_value([e, 1][0])
p w.row
