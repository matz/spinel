# A public method of a module that an extend under a condition places ahead
# of a private one answers first on a run where the extend runs: Spinel
# raises NotImplementedError at the extend there. Here it does not run.
class Object; def x = "o"; end
module R; private def x = "r"; end
class Object; extend R; end
module Q; def x = "q"; end
class Object; extend Q if ARGV.size > 5; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
