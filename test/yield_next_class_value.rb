# A `next` with a Class value leaves a yielded block whose tail has no value.
def t = yield
p t { next Integer if ARGV.empty?; nil.foo }
p t { next Integer }

def u
  yield
rescue NoMethodError
  String
end
p u { next Array }
