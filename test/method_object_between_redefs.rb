class B; def get = 1; end
m = B.new.method(:get)
um = B.instance_method(:get)
class B; def get = 2; end
p m.call, um.bind(B.new).call, B.new.get
