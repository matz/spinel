# respond_to? of a top-level def that a method asks before and after the
# def, and around its visibility words, answers by the def's cells as the
# call beside it does: true for a public version live, and to a true
# include_all for a private one.
def q(o) = [o.respond_to?(:pv), o.respond_to?(:pv, true), (o.pv(1) rescue $!.class)]
p q(5)
public def pv(x) = [:pv, x]
p q(5), q("s")
private :pv
p q(5)
public :pv
p q(5)
def r(o) = [o.respond_to?(:pw), (o.pw(1) rescue $!.class)]
def pw(x) = [:pw, x]
p r(5)
public :pw
p r(5)
private :pw
p r(:s)
