a = [3, 1, 2]
p a.method(:map).call { |x| x * 2 }
p a.method(:select).call { |x| x > 1 }
