# A call of a top-level def whose history makes it undefined, private or
# public: a BasicObject subclass's instance never reaches Object's def (its
# method_missing answers, or the undefined method's error), boxed with values
# that do; an object with singleton methods is named by itself in the errors;
# a class value of no one static class is named at run time.
class BO < BasicObject; end
class BM < BasicObject; def method_missing(n, *a) = [:bm, n, a]; end
module Md; end
so = Object.new
def so.x = 1
def tq = yield rescue $!.message.sub(/0x\h+/, "0x")
def one(o, n) = tq { o.pv(n) }
def cv(o, n) = tq { o.pv(n) }
def all(so) = [one(BO.new, 1), one(BM.new, 2), one(so, 3), one(4, 4), one("s", 5), cv(String, 6), cv(Md, 7)]
p all(so)
def pv(x) = [:pv, x]
p all(so)
public :pv
p all(so)
