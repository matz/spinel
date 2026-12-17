# A key or value whose kind is decided at run time, stored into a typed
# hash a parameter receives, widens the hash, and the caller's with it: a
# String value into a Hash[String, Integer] was stored as 0, and later
# refused with TypeError, as a Symbol key into a Hash keyed by Strings was.
# nil is the value kind's own nil.
def try(label)
  yield
rescue TypeError => e
  puts "#{label}: TypeError: #{e.message}"
end
def pick(i) = i > 0 ? 1 : "z"
def pick_key(i) = i > 0 ? "k" : :k
def put(h, v); h["q"] = v; end
x = {"a" => 1}
put(x, pick(1))
try("value") { put(x, pick(0)) }
p x
def put_nil(h, v); h["n"] = v; end
put_nil(x, 7)
put_nil(x, nil)
p x
def putk(h, k); h[k] = 5; end
y = {"a" => 1}
putk(y, pick_key(1))
try("key") { putk(y, pick_key(0)) }
p y
s = {"a" => "b"}
def puts_v(h, v) = (h["c"] = v)
try("expr value") { p puts_v(s, pick(0)) }
try("expr value int") { puts_v(s, pick(1)) }
p s

# A boxed key through an ivar's hash, a local's, a method one call further
# down, and an op-assign whose value has no kind yet.
class Holder7k
  def initialize; @h = {"a" => 1}; end
  def putk(k) = @h[k] = 5
  def putv(v) = @h["v"] = v
  def h = @h
end
o = Holder7k.new
o.putk(pick_key(1)); o.putk(pick_key(0)); o.putv(pick(1)); o.putv(pick(0))
p o.h
l = {"a" => 1}
l[pick_key(1)] = 2
l[pick_key(0)] = 3
l["w"] = pick(0)
p l
def outer(h, k) = putk(h, k)
n = {1 => 1}
outer(n, ARGV.empty? ? 2 : "two")
outer(n, ARGV.empty? ? "s" : 3)
outer(n, nil)
p n
z = {a: 1}
z.keys.each { |k| putk(z, k) }
[:b, "c", 4].each { |k| putk(z, k) }
p z
def upd(h, k); h[k] ||= []; h[k] << 1; end
g = {"a" => [0]}
upd(g, pick_key(0)); upd(g, pick_key(1))
p g
# the caller's hash is the one widened: a getter's
class Keeper7k
  attr_reader :h
  def initialize = @h = { "a" => 1 }
end
ks = ["x", :y, 3]
kp = Keeper7k.new
putk(kp.h, ks[0])
putk(kp.h, ks[1])
p kp.h, kp.h.equal?(kp.h)
