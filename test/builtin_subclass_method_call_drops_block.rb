class A < Array; end
a = A.new([3, 1, 2])
p a.method(:map).call { |x| x * 2 }
p a.method(:each).call { |x| x }.class
p a.method(:select).call { |x| x > 1 }
