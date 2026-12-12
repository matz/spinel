# the arity raise of Module#name on a class without its own name, when a
# same-named class elsewhere answers an Integer (the call types poly)
class T
  def self.name(x) = 40 + x
  def self.to_s(x) = x * 2
end
module X
  class T; end
end
def check
  r = yield
  puts "ok #{r.inspect}"
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
check { T.name(1) }
check { X::T.name(1) }
check { X::T.to_s(2) }
check { X::T.inspect(3, 4) }
v = (X::T.name(5) rescue "r")
p v
w = [(X::T.to_s(6) rescue nil), T.to_s(3)]
p w
an = Struct.new(:a)
check { an.name }
check { an.name(1) }




module Y
  class T; end
  check { T.name(8) }
  check { T.to_s }
end
