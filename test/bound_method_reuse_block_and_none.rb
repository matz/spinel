m = Array.instance_method(:each).bind([1, 2])
p m.call { |x| p x }
p m.call
p m.call(&nil)
p m.call(&proc { |x| p x })

n = Array.instance_method(:each).bind([3])
p n.call
p n.call { |x| p x }

hh = { a: 1 }
h = Hash.instance_method(:each_pair).bind(hh)
p h.call { |k, v| p [k, v] } == hh
p h.call.class
