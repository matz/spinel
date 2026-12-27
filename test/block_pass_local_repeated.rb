# one local forwarded more than once takes the same path each time: nil-able, a Method, a hash-taking proc
pr = ARGV.empty? ? proc { |x| x * 2 } : nil
p [1].map(&pr), [2].map(&pr), [3, 4].select(&pr)
no = ARGV.empty? ? nil : proc { |x| x }
p [1].map(&no).class, [2].map(&no).class
m = 5.method(:+)
p [1].map(&m), [2].map(&m)
pairs = ARGV.empty? ? proc { |k, v| "#{k}=#{v}" } : nil
p({ a: 1 }.map(&pairs), { b: 2 }.map(&pairs))
def f(pr) = [[1].map(&pr).to_a, [2].map(&pr).to_a]
p f(proc { |x| -x })
p f(nil).map(&:class)
abs = 5.method(:abs)
def t
  yield
rescue ArgumentError => e
  e.message
end
p t { [1].map(&abs) }, t { [2].map(&abs) }
# a forward in a block that a rewrite copies reads a local of a node made in the same round
def mk(a) = a ? proc { |x| x } : nil
made = mk(1)
p [3].each(&made)
