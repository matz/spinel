# The method behind `include M if cond`'s copies of a builtin's name, until
# the include runs, is the builtin's: a call is counted as the builtin
# counts it, a count it never takes raising CRuby's ArgumentError.

def try
  r = yield
  p(r.is_a?(Array) ? [r.class, r.include?(:x)] : (r.is_a?(Integer) ? r.class : r))
rescue ArgumentError => e
  p [e.class, e.message]
end

n = ARGV.size > 7 ? [] : [false]
module M; def methods(*a) = :m; def eql?(*a) = :m; def instance_variable_get(*a) = :m; end
class F; def initialize; @v = 2; end; def x = 1; include M if ARGV.size > 3; end
class T; def x = 1; include M if ARGV.empty?; end
f = F.new
try { f.methods }
try { f.methods(*n) }
try { f.methods(false, 1) }
try { f.eql? }
try { f.eql?(f) }
try { f.eql?(1, 2) }
try { f.instance_variable_get(:@v) }
try { f.instance_variable_get }
try { T.new.methods }
try { T.new.eql? }

# Kernel#method there: the Method of the name it is handed, by a literal, a
# variable and a splat, and the readers of it.
module N; def method(*a) = :n; end
class G; def x = 1; def y = 2; include N if ARGV.size > 3; end
g = G.new
v = ARGV.size > 7 ? :x : :y
def shm(r) = r.is_a?(Method) ? [r.name, r.call, r.owner] : r
p shm(g.method(:x)), shm(g.method(v))
p shm(g.method(*n.map { :x }))
p((g.method(:x).name rescue $!.class))
try { g.method }
try { g.method(:x, 1) }
p((g.method(:nope) rescue $!.class))
