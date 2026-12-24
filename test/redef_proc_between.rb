class B; def get = 1; end
b = B.new
pr = proc { b.get }
m = b.method(:get)
p pr.call, m.call
p b.send(:get), b.public_send(:get)
p [b].map(&:get)
p [1].map { b.get }
class B; def get = 2; end
p pr.call, m.call
p b.send(:get)
p [b].map(&:get)
p [1].map { b.get }
p m.unbind.bind(b).call
