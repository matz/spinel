# A class-side public word whose method name is a variable makes Q's private x
# public on K's class object. CRuby prints "q". Refused.
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Object; extend Q; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
class << K; [:x].each { |n| public n }; end
p K.x
