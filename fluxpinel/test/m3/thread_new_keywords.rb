# the keywords of Thread.new, start and fork are those of the block
Thread.report_on_exception = false
def t = p((yield rescue [$!.class, $!.message]))
def kw(x = nil, *r, k: 0, **o) = [x, r, k, o]
t { Thread.new(a: 1) { |x, **o| [x, o] }.value }
t { Thread.new(1, a: 1) { |x, **o| [x, o] }.value }
t { Thread.new(1, a: 1) { |x, a: 0| [x, a] }.value }
t { Thread.new(1, b: 1) { |x, a: 0| [x, a] }.value }
t { Thread.new(1) { |x, a:| [x, a] }.value }
t { Thread.new({a: 1}) { |x, a: 0| [x, a] }.value }
t { Thread.new(1, {a: 1}) { |x, y = 2, **o| [x, y, o] }.value }
t { Thread.start(1, a: 1) { |*r, **o| [r, o] }.value }
t { Thread.fork(1, a: 1) { |*r| r }.value }
t { Thread.new(1, a: 1) { |x| x }.value }
t { Thread.new(1, a: 1) { |x, y| [x, y] }.value }
t { h = {}; Thread.new(1, **h) { |*r, **o| [r, o] }.value }
t { h = {a: [1]}; Thread.new(**h) { |a:| a << 2 }.value; h }
t { Thread.new(1, 2, k: 3, z: 4, &method(:kw)).value }
t { Thread.new(1, k: 3, &->(x, k:) { [x, k] }).value }
t { Thread.new(1, j: 3, &->(x, k: 0) { [x, k] }).value }
t { Thread.new(*[Hash.ruby2_keywords_hash({a: 1})]) { |x, **o| [x, o] }.value }
t { Thread.new(k: 1) { |k:| Thread.new(2, k: k) { |x, k:| [x, k] }.value }.value }
t { Thread.new(k: 1) { |k:| Thread.pass; [kw(5), k] }.value }
t { Array.new(4) { |i| Thread.new(i, n: i * 2) { |x, n:| Thread.pass; [x, n] } }.map(&:value) }
