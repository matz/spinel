# A call of a top-level def that the def's history makes undefined, private
# or public on an object whose class answers other names by method_missing
# reaches that hook while no version open to the call is live, and the def
# once one is: on an instance of the class, of a subclass, of an includer of
# a module's hook, with and without respond_to_missing?, alone and boxed with
# other values, two calls in one statement and in a method's tail.
class MM; def method_missing(n, *a) = [:mm, n, a]; def respond_to_missing?(*) = true; end
class MN; def method_missing(n, *a) = [:mn, n, a]; end
class Sub < MN; end
module Ghost; def method_missing(n, *a) = [:gh, n, a]; end
class GG; include Ghost; end
def tq = yield rescue $!.message
def one(o, n) = tq { o.pv(n) }
def two(o, n) = tq { [o.pv(n), o.pv(n + 10)] }
def tail(o, n)
  o.pv(n)
end
def all
  vs = [MM.new, MN.new, Sub.new, GG.new, 1]
  [one(MM.new, 1), one(GG.new, 2), two(MN.new, 3), tq { tail(Sub.new, 4) }] +
    vs.each_with_index.map { |v, i| one(v, i + 10) }
end
p all
def pv(x) = [:pv, x]
p all
public :pv
p all
private :pv
p all
