# Range#initialize called by name on a Range subclass instance answers nil,
# as a value, in a block and in a map, and still sets the ends.
class R < Range; end
def t = yield
r = R.allocate
x = r.send(:initialize, 1, 2)
p x
p r
p(t { R.allocate.send(:initialize, 3, 4) })
p [1].map { R.allocate.send(:initialize, 1, 2) }
p R.allocate.__send__(:initialize, 5, 6)
q = R.allocate
p q.instance_eval { initialize(1, 9) }
p q
y = (ARGV.empty? ? R.allocate.send(:initialize, 7, 8, true) : nil)
p y
s = R.allocate
s.send(:initialize, 2, 5, true)
p s, s.to_a
class S < R; def initialize(a, b) = super(a, b + 1); end
p S.new(1, 2)
