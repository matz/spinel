def fv(h, &b) = h.fetch_values("a", "c", &b)
p fv({"a" => 1}) { |k| k * 2 }
begin
  fv({"a" => 1})
rescue KeyError => e
  puts e.message
end

def fs(h, &b) = h.fetch_values(:x, :y, &b)
p fs({x: 1}) { |k| k.to_s }

def fi(h, &b) = h.fetch_values(1, 7, &b)
p fi({1 => :one}) { |k| k + 100 }

pr = proc { |k| "none:#{k}" }
p({"a" => 1}.fetch_values("a", "z", &pr))

def fa(a, &b) = a.fetch_values(5, 0, &b)
p fa([1]) { |i| i * 2 }
begin
  fa([1])
rescue IndexError => e
  puts e.message
end

class H < Hash
  def fetch_values(*keys, &block) = super
end
h = H.new
h["a"] = 1
p h.fetch_values("a", "q") { |k| k.upcase }

# with no key the block is not called, and the answer is still an Array the
# fallback values could mix into
x = [1, 2].fetch_values { |i| i }
p x
def fz(a, &b) = a.fetch_values(&b)
p fz([1.5]) { |i| i }

# a key of another class than the table's, a Symbol and a Method as the block
def hm(h, &b) = h.fetch_values(:a, 3, &b)
p hm({a: 1}) { |k| k.inspect }
p [3].fetch_values(0, 4, &:succ)
p({1 => 2}.fetch_values(1, 5, &:to_s))
m = 12.method(:+)
p [3].fetch_values(0, 4, &m)

# a computed send hands its block on to every arity of fetch_values
def snd(o, m, *a, &b) = o.__send__(m, *a, &b)
p snd([4, 1, 3], :fetch_values)
p snd([4, 1, 3], :fetch_values, 7) { |i| i * 10 }
p snd([4, 1, 3], :map) { |i| i * 10 }
