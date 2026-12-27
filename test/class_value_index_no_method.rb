# A class or a module that has no `[]`, held in a value whose class is known
# only at run time, raises NoMethodError for `x[k]`. It read nil.
class Plain; end
Pair = Struct.new(:a, :b)

def try
  p yield
rescue NoMethodError => e
  puts e.message
  p e.name, e.args
end

[String, Comparable, Plain, [7, 8]].each do |x|
  try { x[0] }
  try { x["k"] } unless x.is_a?(Array)
end
s = [String, 1][ARGV.size]
try { s[nil] }
try { s[:a] }
try { s&.[](0) }
try { s.send(:[], 0) }

# the ones that have it
h = [Hash, 1][ARGV.size]
try { h[[[1, 2]]] }
a = [Array, 1][ARGV.size]
try { a[1] }
try { a["x"] }
q = [Pair, 1][ARGV.size]
try { q[3].a }
d = [Dir, 1][ARGV.size]
try { d["no-such-file*"] }
