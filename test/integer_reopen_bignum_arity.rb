# Both Integer representations reject the same arguments. Another class
# in the same array can accept the call.
class Integer
  def two(a, b) = [self, a, b]
  def key(a, k: 0) = [self, a, k]
  def req(k:) = yield(k)
end
class Box
  def two(a) = a
  def key = :box
end

def try
  yield
rescue ArgumentError, NoMethodError => e
  [e.class, e.message]
end

x = [2**70, 5, nil][ARGV.size]
p try { x.two(1) }, try { x.two(1, 2, 3) }
p try { x.key(1, z: 2) }, try { x.key }
p try { x.req { |v| v } }
p x.two(1, 2), x.key(1, k: 3)

calls = 0
[2**70, 7, Box.new].each do |v|
  p try { v.two(calls += 1) }, try { v.key }
end
p calls
