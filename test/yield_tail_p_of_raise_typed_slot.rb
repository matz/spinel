# A spliced block whose tail is `p` of a call that raises NoMethodError,
# beside a block that yields a Boolean or an Integer: the raise comes
# first, the yield's typed slot is not written
class K
  def initialize(v) = @v = v
end
def try
  (yield).tap { }
rescue NoMethodError => e
  puts "no method"
end
a = K.new(1)
b = K.new(1)
try { p a.between?(b, b) }
try { p a.clamp(b, b).v }
def try2
  x = yield
  x
rescue NoMethodError
  :nm
end
p(try2 { 3 > 2 })
p(try2 { p a.zork })
def try3 = (yield).tap { }
p(try3 { 3 })
p((try3 { p a.zork } rescue :raised))
