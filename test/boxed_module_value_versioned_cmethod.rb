# A boxed module value's call of a module method whose calls are versioned
# (one runs before its def) is armed with the entry that dispatches the
# versions: `v.puts(4)` on `v = [M, 1].first` runs M's method, though an
# `include M` into Object after the def makes M's private instance method
# reachable from every object.
def t
  r = yield
  r.inspect
rescue NoMethodError => e
  e.class.to_s
end
module M; end
module N; end
puts t { M.puts(4) }
puts t { N.cnt(1) }
module M
  def puts(*a) = [:mf, a]
  module_function :puts
end
module N
  def self.cnt(x) = x + 1
end
v = [M, 1].first
w = [N, "s"].first
puts t { v.puts(4) }
puts t { [v.puts(5), w.cnt(6)] }
puts t { w.cnt(7) }
puts t { [1, 2].map { |i| v.puts(i) } }
include M
$stdout.puts t { v.puts(8) }
$stdout.puts t { [M, 2].last.puts(9) }
$stdout.puts t { 3.send(:puts, 1) }
