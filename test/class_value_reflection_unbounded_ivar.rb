# Class-value reflections on an ivar whose ClsSet is unbounded or builtin-tainted
# (e.g. fed through an array element lookup) still emit trial arms for program classes.
class Alpha
  @@cv = :alpha_cv
  MY_C = 1
  def alpha_m; 1; end
end

class Holder
  def initialize(t); @t = t; end
  def im; @t.instance_methods(false); end
  def cv; @t.class_variable_get(:@@cv); end
  def cd(sym); @t.const_defined?(sym); end
end

def pick(a); a[0]; end

h1 = Holder.new(pick([Alpha, 123]))
h2 = Holder.new(pick([123, Alpha]))
p (h1.im rescue $!.class)
p (h1.cv rescue $!.class)
p (h1.cd(:MY_C) rescue $!.class)
p (h2.im rescue $!.class)
