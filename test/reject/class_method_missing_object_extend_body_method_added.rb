# A method_added hook runs inside `private def`, while the method is still
# public: a mark after the statement would be late, so the call is refused.
class Object; def zorp = "obj"; end
module R; def self.method_added(n) = (p [:added, g]); end
class Object; extend R; end
class J; def self.method_missing(n, *a) = "mm:#{n}"; end
def g = J.zorp
p g
module R; private def zorp = 1; end
p g
