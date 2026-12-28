# As object_method_ivar_four_paths, over the defs of a subclass, a class method, a bound Method and an instance_eval block
def app(i) = (@a ||= []) << i
def cnt(x = 1) = @n = (@n || 0) + x
def hput(k, v) = ((@h ||= {})[k] = v; @h.size)
def seen = [defined?(@a), defined?(@n), @a, @n, @h]
class K
  def go(i) = [app(i), cnt, hput(i, :k), seen]
  def self.cgo(i) = [app(i), cnt(2), hput(i, :c), seen]
  def peek = [@a, @n, @h]
  def set = @n = 100
end
class L < K; def go(i) = super(i * 10); end
k = K.new; l = L.new
2.times do |i|
  p app(i), cnt, hput(i, :m), seen
  p k.go(i), l.go(i), K.cgo(i), L.cgo(i)
  p send(:app, :s), send(:cnt, 5), k.send(:app, :ks), k.send(:cnt, 7), l.send(:hput, :z, 1)
  m = method(:app); km = k.method(:cnt)
  p m.call(:m), km.call(3), m.unbind.bind(l).call(:lb), km.unbind.bind_call(self, 4)
  self.instance_variable_set(:@n, self.instance_variable_get(:@n) + 1000); k.set
  k.instance_variable_set(:@a, [:fresh]) if i == 0
  p cnt, k.peek, l.peek, K.instance_variable_get(:@n), k.instance_variables.sort
  @a << :main_direct
  p seen, k.instance_eval { app(:ie); seen }
end
p defined?(@n), cnt, k.go(9)
