# A super with a list whose count the run gives into a builtin of bounded
# counts (a bare super from a rest, an explicit splat) calls the builtin with
# that many arguments, and a count it never takes raises CRuby's ArgumentError.

def try
  r = yield
  p(r.is_a?(Array) ? [r.class, r.include?(:x)] : (r.is_a?(Integer) ? r.class : r))
rescue ArgumentError => e
  p [e.class, e.message]
end

class K
  def initialize; @v = 1; end
  def x = 1
  def methods(*a) = super
  def public_methods(*a) = super(*a)
  def singleton_methods(*a) = super
  def hash(*a) = super
  def frozen?(*a) = super
end
k = K.new
n = ARGV.size > 7 ? [] : [false]
try { k.methods }
try { k.methods(false) }
try { k.methods(*n) }
try { k.methods(false, 1) }
try { k.methods(1) }
try { k.public_methods }
try { k.public_methods(*n) }
try { k.public_methods(nil, 2) }
try { k.singleton_methods(*n) }
try { k.hash }
try { k.hash(*n) }
try { k.frozen? }

