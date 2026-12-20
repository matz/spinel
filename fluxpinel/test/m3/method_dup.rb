# Method#dup, Method#clone, UnboundMethod#dup, and UnboundMethod#clone.

def t
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

class Box
  def initialize(v) = @v = v
  def add(n) = @v + n
end

b = Box.new(10)
m = b.method(:add)
md = m.dup
mc = m.clone
p [m == md, m.equal?(md), md.call(5), md.to_proc.call(7), md.frozen?]
p [m == mc, m.equal?(mc), mc.call(5), mc.frozen?]

m.freeze
p [m.frozen?, m.dup.frozen?, m.clone.frozen?]

bm = "abc".method(:upcase)
p [bm == bm.dup, bm.equal?(bm.dup), bm.dup.call]

u = Box.instance_method(:add)
ud = u.dup
uc = u.clone
p [u == ud, u.equal?(ud), ud.bind_call(b, 3), ud.frozen?]
p [u == uc, u.equal?(uc), uc.bind_call(b, 4), uc.frozen?]

u.freeze
p [u.frozen?, u.dup.frozen?, u.clone.frozen?]

bu = Object.instance_method(:to_s)
p [bu == bu.dup, bu.equal?(bu.dup), bu.dup.name, bu.dup.owner == bu.owner]
su = String.instance_method(:upcase)
p [su == su.dup, su.equal?(su.dup), su.dup.bind_call("ok")]

t { m.dup(1) }
t { m.clone(freeze: false) }
t { u.dup(1) }
t { u.clone(freeze: false) }
