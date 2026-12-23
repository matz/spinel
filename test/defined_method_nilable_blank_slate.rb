# defined?(o.m) where o holds an instance of a BasicObject subclass that
# may also be nil: the call is not run, and the answer is the method of
# the class the value has at run time (NilClass's for nil).
class C < BasicObject
  def hi = 1
end

def ask(o)
  [defined?(o.__id__), defined?(o.equal?), defined?(o.__send__), defined?(o.nil?),
   defined?(o.inspect), defined?(o.hi), defined?(o.foo)]
end

o = C.new
o = nil if ARGV.size > 99
p defined?(o.__id__), defined?(o.equal?), defined?(o.hi), defined?(o.nil?)

q = nil
q = C.new if ARGV.size > 99
p defined?(q.__id__), defined?(q.nil?), defined?(q.inspect), defined?(q.hi)

p ask(C.new)
p ask(nil)
