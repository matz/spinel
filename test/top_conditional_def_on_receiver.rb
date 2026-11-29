# A top-level def made in a branch is Object's public method when its
# branch runs: a call on another receiver runs the arm the branch made,
# with that receiver as self, the call's block and the yield's value; a
# break leaves the call with its value; and a branch that did not run
# leaves the method undefined for the receiver the call names.
def tr = yield rescue $!.message[0, 60]
c = ARGV.size == 0

# in both arms, not yielding
if c
  public def cn(x) = [:a, self.class, x]
else
  public def cn(x) = [:b, self.class, x]
end
p "s".cn(1), :q.cn(2), 7.cn(3), cn(4)
"s".cn(5)
def outer_n(o) = o.cn(6)
p outer_n("t"), outer_n(:r), outer_n(nil)
def outer_n2(o) = [o.cn(7), o.cn(8)]
p outer_n2(1.5)

# in both arms, yielding
if c
  public def cy(x) = [:a, self.class, x, (yield(x) if block_given?)]
else
  public def cy(x) = [:b, self.class, x, (yield(x) if block_given?)]
end
p "s".cy(1) { |v| v + 1 }
"s".cy(2) { |v| p [:in, v] }
p :q.cy(3)
p 7.cy(4) { |v| break [:br, v] }
p cy(5) { |v| v * 10 }
def outer_y(o) = o.cy(6) { |v| [v, self.class] }
p outer_y("t"), outer_y(:r)
def outer_y2(o, &b) = o.cy(7, &b)
p outer_y2(8) { |v| v - 1 }

# a break out of an arm that always yields
if c
  public def cb(x) = [:a, self.class, x, yield(x)]
else
  public def cb(x) = [:b, x, yield(x)]
end
p cb(6) { |v| break [:br3, v] }
p 7.cb(4) { |v| break [:br4, v] }

# in one arm only, yielding, the arm taken
if c
  public def oy(x) = [:a, self.class, x, (yield(x) if block_given?)]
end
p "s".oy(1) { |v| v + 1 }
"s".oy(2) { |v| p [:in, v] }
p :q.oy(3)
p 7.oy(4) { |v| break [:br, v] }
p oy(5) { |v| v * 10 }
def outer_o(o) = o.oy(6) { |v| [v, self.class] }
p outer_o("t"), outer_o(:r)

# in one arm only, the arm not taken
if ARGV.size > 5
  public def oz(x) = [:a, self.class, x, (yield(x) if block_given?)]
end
p tr { "s".oz(1) { |v| v + 1 } }
p tr { :q.oz(3) }
p tr { oz(5) { |v| v * 10 } }
def outer_z(o) = o.oz(6) { |v| [v, self.class] }
p tr { outer_z("t") }

# private: explicit receivers and public_send refuse, naming the receiver
if c
  def pv(x) = [:a, self.class, x, (yield(x) if block_given?)]
else
  def pv(x) = [:b, x]
end
p tr { "s".pv(1) }, tr { :q.public_send(:pv, 2) }, tr { pv(3) { |v| v } }, tr { public_send(:pv, 4) }
def outer_p(o) = tr { o.pv(5) { |v| v } }
p outer_p("t")
