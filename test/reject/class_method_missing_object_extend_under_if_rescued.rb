# A rescue around the class body could catch the NotImplementedError of a
# conditional extend and go on: refused.
class Object; def x = "o"; end
module Q; def x = "q"; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
begin
  class Object; extend Q if ARGV.empty?; end
rescue NotImplementedError
end
p K.x
