# The value of a Fiber storage store of an empty literal or nil, which has no
# type of its own, is what was stored: an arm of a conditional gave nil for it.
Fiber[:a] = 1
def f(c, k)
  c ? (Fiber[k] = []) : [1]
end
x = f(true, :q)
x << 3
p x, Fiber[:q]
y = ARGV.empty? && (Fiber[:e] = {})
p y, Fiber[:e]
z = (Fiber[:n] = nil) || 4
p z
w = ARGV.empty? ? (Fiber[:m] = nil) : 5
p w
v = ARGV.empty? ? (Fiber[:h] = {}) : { a: 1 }
v[:b] = 2
p v, Fiber[:h]
u = ARGV.empty? ? (Fiber[:s] = "s") : nil
p u
t = ARGV.empty? ? (Thread.current[:l] = []) : [1]
p t, Thread.current[:l]

# On a receiver that may be the Fiber class or an object with a method_missing.
class Opt
  def initialize = @h = {}
  def method_missing(name, *args)
    @h[name] = args
  end
  def respond_to_missing?(*) = true
end

def store(params, k)
  r = (params[k] = [])
  r << 1
  params[k] = {} if params[k].nil?
  r
end
p store({}, "a")
xs = [{}, Opt.new, Fiber]
p store(xs[ARGV.size], "b")
p store(xs[ARGV.size + 2], :c), Fiber[:c]

# So is the value of an instance_variable_set on a builtin value.
s = +"s"
p(ARGV.empty? ? s.instance_variable_set(:@k, []) : [1])
p(ARGV.empty? ? s.instance_variable_set(:@k, {}) : { a: 1 })
p(ARGV.empty? ? s.instance_variable_set(:@k, nil) : 5)
list = ARGV.empty? ? s.instance_variable_set(:@list, []) : [1]
list << 2
p s.instance_variable_get(:@list)
