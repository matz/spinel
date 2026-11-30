# A subclass's method_missing whose super the compiler does not follow (one
# a module defines, one that takes `...`) is not run for a call behind an
# include only the run time decides, as the split does not run it either:
# the receiver gets the error that super raises where the hook answers
# nothing else, NameError for a bare call, NoMethodError for any other.
def show(&b) = p((b.call rescue [$!.class, $!.message]))
module P; def lo = :p; end
module MM; def method_missing(n, *a) = n == :qq ? 2 : super; end
class K
  include P if ARGV.size > 3
  def pbare = lo
  def parens = lo()
  def selfd = self.lo
end
class Y < K; include MM; def method_missing(n, *a) = n == :zz ? 1 : super; end
class W < K; include MM; end
class Z < K; def method_missing(...) = super; end
show { Y.new.pbare }
show { Y.new.parens }
show { Y.new.selfd }
show { W.new.pbare }
show { W.new.parens }
show { Z.new.pbare }
show { Z.new.parens }
show { K.new.pbare }
show { K.new.parens }
