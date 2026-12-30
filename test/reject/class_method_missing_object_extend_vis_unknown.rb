# R's x is private only on runs that take the condition. The record does not
# know its visibility at the call: refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
module R
  include Q
  def x = super
  private :x if ARGV.size > 5
end
class Object; extend R; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
p K.x
