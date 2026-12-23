# The new Array a builtin answers for a receiver of more than one kind
# (`x.bytes`, x a String or an Integer) is the call's own: a store of
# another kind into it widens it where it is built, as it does for a
# receiver of one kind -- through a method's value, a local, an ivar.

def y1(a) = yield(a)

def mk(x) = x.bytes
a = mk(ARGV.size > 5 ? 1 : +"ab"); y1(a) { |x| x << +"s" }; p a

def sp(x) = x.split(",")
b = sp(ARGV.size > 5 ? 1 : +"a,b"); y1(b) { |x| x << 3 }; p b

z = ARGV.size > 5 ? 1 : +"cd"
c = z.chars
c.each { |e| e.upcase! }
y1(c) { |e| e << 7 }; p c

class K; attr_reader :v; def initialize(x) = (@v = x.bytes); end
k = K.new(ARGV.size > 5 ? 1 : +"ef"); y1(k.v) { |x| x << +"t" }; p k.v
