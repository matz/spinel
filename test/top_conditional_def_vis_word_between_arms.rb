# A visibility word between a conditional top-level def's arms and a
# later def of the name changes the method an arm made: calls with a
# receiver after it are refused as private, until a public def replaces it.
def tr = yield rescue $!.message[0, 70]
def b1 = 5.rw(1)
def b2 = "q".rw(2)
def all = [tr { b1 }, tr { b2 }]
p all
c = ARGV.size == 0
if c
  public def rw(x) = [:a, self.class, x]
else
  public def rw(x) = [:b, x]
end
p all
private :rw
p all
public def rw(x) = [:c, x]
p all

# a word in a branch, then more arms
def all2 = [tr { 5.rv(1) }, tr { "q".rv(2) }, tr { rv(3) }, tr { 5.public_send(:rv, 4) }]
if c
  public def rv(x) = [:a, self.class, x]
end
private :rv if c
p all2
unless c
  public def rv(x) = [:b, x]
end
p all2
public def rv(x) = [:c, x]
p all2
private :rv
p all2
