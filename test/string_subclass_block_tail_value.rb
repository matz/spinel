# A block whose value is a String subclass instance a call answers hands
# the instance on to the method that yields.
class Name < String; end
a = Name.new("left-")
b = Name.new("Right")
def t = yield.inspect
def u = yield
puts t { a.dup.concat(b) }
puts t { a.dup << b }
puts t { a.dup.prepend(b) }
puts t { Name.new("q") }
r = u { a.dup.replace(b) }
p r, r.class
p u { a.dup.upcase! }
