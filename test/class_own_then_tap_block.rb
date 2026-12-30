# A class's own `def self.then`, `self.tap` or `self.yield_self`, called with a
# block on a class only the run knows, runs in place of the builtin's; a class
# without one, and any other value, takes the builtin's.
class A
  def self.then = [:own_then, yield(1)]
  def self.tap = [:own_tap, yield(2)]
  def self.yield_self = [:own_ys, yield(3)]
  def self.run = self.then { |x| x }
  def run = self.class.then { |x| x }
end
class B < A
  def self.then = [:b, super { |y| yield(y + 100) }]
end
class C
  def self.run = self.then { |x| x.name }
  def run = self.class.then { |x| x.name }
end
module D; end

def th(k) = k.then { |x| [:blk, x] }
def ta(k) = k.tap { |x| p [:blk, x] }
def ys(k) = k.yield_self { |x| [:blk, x] }
[A, B, C, D].each { |k| p th(k), ta(k), ys(k) }

# beside values that are no class
[A, C, 5, "s", nil].each do |k|
  p(k.then { |x| x.class })
  p(k.tap { |x| p x.to_s })
end

# self, and an object's class
p A.run, B.run, C.run, A.new.run, B.new.run, C.new.run

# the block's jumps, and a variable it writes
def br(k) = k.then { |x| break :out if x; 1 }
def nx(k) = k.then { |x| next :nx if x; 1 }
def rt(k)
  k.then { |x| return [:ret, x] }
  :no
end
[A, C, 5].each { |k| p br(k), nx(k), rt(k) }
n = 0
[A, C, 5].each { |k| k.then { |x| n += 1 }; k.tap { |x| n += 10 } }
p n

# a block passed on, a Symbol, a send and a safe navigation
def fw(k, &b) = k.then(&b)
p fw(A) { |x| [x] }, fw(C) { |x| [x] }
[A, C, 3].each { |k| p k.then(&:to_s) }
def se(k) = k.send(:then) { |x| [x] }
def ps(k, n) = k.public_send(n) { |x| [x] }
p se(A), se(C), ps(A, :then), ps(C, :then)
def sn(k) = k&.then { |x| [x] }
p sn(A), sn(C), sn(nil), sn(3)

# without a block
def nb(k) = k.then
p nb(C).class
begin
  nb(A)
rescue LocalJumpError => e
  puts e.message
end
