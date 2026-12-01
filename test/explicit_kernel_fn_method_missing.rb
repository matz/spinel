# Kernel's functions (format, rand, putc, readline, ...) are private methods
# of every object, so a call with an explicit receiver (not `self.`) or a
# public_send does not run them: the receiver's method_missing answers the
# call when its class chain has one, and the call raises NoMethodError
# "private method 'format' called for ..." when none does, as a
# method_missing's super tells it. A `self.` call and a bare one still run
# Kernel's function. A class's private_method_defined? answers for Kernel's
# functions by a name only the run time knows too.

class K; def method_missing(n, *a) = [:mm, n, a]; end
class J < K; end
module M; def method_missing(n, *a) = [:mod, n]; end
class A; include M; end
class S; def method_missing(n, *a) = n == :rand ? [:smm, n] : super; end
class P
  def method_missing(n, *a) = [:pmm, n]
  def own = format("%02d", 3)
  def mine = self.format("%03d", 4)
end
class R; end
class O; public :putc; end
class B < BasicObject; end

def try
  p yield
rescue NoMethodError => e
  puts e.message
end

# the receiver's chain has a method_missing
try { K.new.format("%d", 1) }
try { K.new.rand(5) }
try { K.new.putc(65) }
try { K.new.readline }
try { J.new.sprintf("%s", :x) }
try { A.new.format("%d", 2) }
try { K.new.public_send(:format, "%d", 3) }
try { S.new.rand(2) }
try { S.new.format("%d", 4) }
# self and a bare call run Kernel's function
try { P.new.own }
try { P.new.mine }
try { P.new.format("%d", 5) }
# no method_missing on the chain
try { R.new.format("%d", 6) }
try { R.new.rand(1) }
# a receiver that may be nil: nil has no method_missing, and raises for the name called
kn = ARGV.empty? ? nil : K.new
try { kn.format("%d", 7) }
try { kn.zork(8) }

# private_method_defined? of a computed name
names = [:format, :putc, :zork]
names.each { |n| p [n, R.private_method_defined?(n), O.private_method_defined?(n), O.public_method_defined?(n), B.private_method_defined?(n)] }
