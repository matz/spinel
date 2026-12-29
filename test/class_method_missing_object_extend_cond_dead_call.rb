class Object; def x = "o"; end
module Q; def x = "q"; end
class K; def self.method_missing(n) = "mm"; end
class Object; extend Q if ARGV.empty?; end
p(Object.new.x)
p K.x if ARGV.size > 0
