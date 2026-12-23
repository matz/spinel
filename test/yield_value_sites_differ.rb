# A yield whose call sites' blocks give values of differing types keeps each block's value
def i
  yield
rescue ArgumentError
  nil
end
x = (i { nil.foo } rescue 77)
p x
p i { "s" }

def j; yield; end
def o
  j { next yield }
end
p o { 4 }
p o { next 4.5 }

# a site with a typed `next` before a tail that has no type leaves the yield as its first site types it
def a; yield; end
p a { nil }
p a { next :q if ARGV.empty?; nil.foo }

def b; yield; end
p b { next 4.5 if ARGV.empty?; nil.foo }
p b { next 4 if ARGV.empty?; nil.foo }
p b { {a: 1} }

def c; r = yield; r.is_a?(Integer) ? r + 1 : r; end
p c { next [1, 2] if ARGV.empty?; nil.foo }
p c { 2**70 }

def d; r = nil; 2.times { r = yield }; r; end
p d { next :q if ARGV.empty?; nil.foo }
p d { 1 }
