# bind_call on an UnboundMethod of a class method that a variable, an Array or a
# yield passed on: the class it is bound to is checked, and its block is the call's.
def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
class Base
  def self.optional(x = block_given? ? yield(1) : :none) = x
end
class Sub < Base
end
p y(Base.method(:optional).unbind) { |v| v }.bind_call(Sub) { |x| [x, block_given?] }

class Origin
  def self.o(x = 1, *r, k: 0) = [self, x, r, k]
  def self.y(x) = yield(x + 1)
  def self.z = :z
end
class Under < Origin; end
class Apart
  def self.o(x) = [:other, self, x]
end
list = [Origin.method(:o).unbind, Origin.method(:y).unbind, Apart.method(:o).unbind]
p list[0].bind_call(Under, "s", 2, k: 3)
p list[1].bind_call(Under, 4) { |v| v * 2 }
p list[2].bind_call(Apart, nil)
begin; list[0].bind_call(Apart, 1); rescue TypeError => e; p e.class; end
begin; list[0].bind_call(3, 1); rescue TypeError => e; p e.message; end
begin; list[2].bind_call(Origin, 1); rescue TypeError => e; p e.message; end
class Origin
  def self.o(x) = [:later, x]
end
p list[0].bind_call(Under, 7)
p [Origin.method(:o).unbind, 0][0].bind_call(Under, 7)
begin; list[1].bind_call(Under, 1, 2) { 1 }; rescue ArgumentError => e; p e.message; end

class Q; def self.w(x, k: 1) = [self, x, k]; end
class R < Q; end
def pick(m) = m
def go(u, c) = u.bind_call(c, 5, k: 2)
p go(Q.method(:w).unbind, R)
@u = Q.method(:w).unbind
p @u.bind_call(R, "a")
f = [true, false].map { |b| b ? Q.method(:w).unbind : nil }
p f[0].bind_call(Q, 2.5)
