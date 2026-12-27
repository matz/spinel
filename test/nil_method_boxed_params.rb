# spinel: int64
# The parameters of a method the program gives NilClass take whatever the
# calls pass, on a receiver of one type that is nil and on one of another.
class NilClass
  def zq(a) = [:n, a]
  def zc(a) = a.class
  def zi(a) = "<#{a.inspect}>"
  def eql?(o) = [:e, o]
  def include?(o) = o.class
  def index(a = 1) = ["q", a]
  def concat(a) = [:c, a]
  def ==(o) = o.class
  def [](i) = "#{i.inspect}!"
end

class Ob; end

def int(f) = f ? 4 : nil
def flo(f) = f ? 1.5 : nil
def str(f) = f ? "xy" : nil
def arr(f) = f ? [7] : nil
def ha(f) = f ? {a: 1} : nil
def obj(f) = f ? Ob.new : nil

def try
  p yield
rescue NoMethodError, TypeError => e
  puts e.class
end

try { int(false).zq(nil) }
try { int(false).zq(4) }
try { obj(false).zc(nil) }
try { obj(false).zc(0.5) }
try { flo(false).zi(6_000_000_000) }
try { int(false).zi(10**20) }
try { ha(false).eql?(0.5) }
try { int(false).eql?(true) }
try { arr(false) == 10**20 }
try { str(false) == 6_000_000_000 }
try { str(false).include?("z") }
try { arr(false).include?(1..2) }
try { [str(false)&.index("w")] }
try { str(false).index("w") }
try { str(false).concat("z") }
try { int(false)[0.5] }
try { ha(false)[:w] }
try { str(false)[nil] }

try { int(true).zq(nil) }
try { obj(true).zc(0.5) }
try { ha(true).eql?(0.5) }
try { int(true).eql?(4) }
try { str(true).include?("x") }
try { arr(true).include?(7) }
try { str(true).index("y") }
try { int(true)[2] }
try { ha(true)[:a] }
try { str(true)[0] }
