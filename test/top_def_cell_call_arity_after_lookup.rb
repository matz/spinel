# A call of a top-level def that may run before or after the def, or while
# the def is private, looks the method up and checks its visibility before
# its argument count, as CRuby does: an undefined or private method is
# refused as such, and only a public one raises ArgumentError for the count.
def kc(x, &b) = b ? b.call(x) : :none
def kind(i) = i.zero? ? :side : :pred
def tr = yield rescue $!.message[0, 70]
p tr { kc(3, &kind(ARGV.size)) }
p tr { kc(3, &kind(1)) }
def side(v) = (puts "side"; v)
p tr { kc(3, &kind(ARGV.size)) }
public :side
p tr { kc(3, &kind(ARGV.size)) }

def eff(x) = (puts "eff #{x}"; x)
def calls(o) = [tr { o.sd }, tr { o.sd(eff(1), eff(2)) }, tr { o.sd(5) }]
p calls(3)
def sd(v) = [:sd, self.class, v]
p calls(3), calls("s")
public :sd
p calls(3), calls("s")
x = ARGV.size == 0 ? 1 : "z"
p tr { x.sd }, tr { x.sd(1, 2) }
private :sd
p tr { x.sd }, tr { 7.public_send(:sd) }, tr { [1, 2].map(&:sd) }
