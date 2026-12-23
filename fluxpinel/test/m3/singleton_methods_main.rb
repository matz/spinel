# singleton_methods at the top level, and on a BasicObject, which lacks it.
def t
  r = yield
  p r
rescue => e
  p [e.class, e.message.sub(/0x\h+/, "X")]
end

t { singleton_methods }
t { singleton_methods(false) }
t { singleton_methods(true).class }
t { singleton_methods(1, 2) }
t { self.singleton_methods(1, 2) }
def self.mm = 1
t { singleton_methods.sort }
t { self.singleton_methods.sort }
def self.inspect = "x"
t { singleton_methods.sort }
class << self
  private :to_s
end
t { singleton_methods.sort }

class Bo < BasicObject; end
[::BasicObject.new, Bo.new].each do |o|
  t { o.singleton_methods }
  t { o.singleton_methods(1, 2) }
end
o = ::BasicObject.new
def o.singleton_methods(*a) = a
t { o.singleton_methods(1, 2) }
