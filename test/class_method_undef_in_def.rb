# A class method undefined or removed while the program loads is gone from
# the bodies of methods and blocks that run later.

def err
  yield
rescue NoMethodError => e
  e.class
end

class A; def self.m = 1; class << self; undef m; end; end
def fa = A.m
p err { fa }
p A.respond_to?(:m)
p err { [1].map { A.m } }

class B; def self.m = 2; class << self; undef_method :m; end; end
def fb = B.m
p err { fb }
p B.respond_to?(:m)

class P; def self.m = :parent; end
class Q < P; def self.m = :child; class << self; remove_method :m; end; end
def fq = Q.m
p fq
p Q.respond_to?(:m)

class R; def self.m = 3; class << self; undef m; end; end
class S < R; end
def fs = S.m
p err { fs }
p S.respond_to?(:m)

class T; def self.m = 4; end
def ft = T.m
p ft

class U; def self.m = 5; def self.run = self.m; class << self; undef m; end; end
p err { U.run }

l = [1, 2].lazy.map { err { A.m } }
p l.first(2)
