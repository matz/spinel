# A class body that runs again gives each object's method that run's local,
# which one global cannot hold: the call stays refused.
$n = 0
$boxes = []
2.times do
  class Box
    $n += 1
    x = $n
    o = Object.new
    o.define_singleton_method(:get) { x }
    $boxes << o
  end
end
p $boxes.map(&:get)
