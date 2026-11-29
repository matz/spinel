# A yielding top-level def called on another receiver while its versions
# are told apart at run time counts the call's arguments as a direct call
# does: too many or too few raise ArgumentError once the method is found
# public, and an undefined or private one is refused as such first.
def tr = yield rescue $!.message[0, 70]
def eff(x) = (puts "eff #{x}"; x)
def calls(o) = [tr { o.sy(eff(3), eff(4)) { |v| v } }, tr { o.sy { |v| v } }, tr { o.sy(5) { |v| v + 1 } }]
p calls(3)
def sy(v) = [:sy, self.class, yield(v)]
p calls(3), calls("s")
public :sy
p calls(3), calls("s"), calls(nil)
c = ARGV.size == 0
if c
  public def cy(x) = [:a, yield(x)]
else
  public def cy(x) = [:b, yield(x)]
end
p tr { 3.cy(1, 2) { |v| v } }, tr { cy(1, 2) { |v| v } }, tr { 3.cy { |v| v } }, tr { :s.cy(1) { |v| v } }
