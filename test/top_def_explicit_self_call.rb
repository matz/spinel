# An explicit `self.m` in a top-level method is the same lookup as the bare
# call: it reaches a private top-level def, on the receiver the method runs
# on, and the def it reaches runs on that receiver too.

def inner = self.class
def outer = self.inner
class S
  def inner = :s_own
end
p S.new.send(:outer), nil.send(:outer), 3.send(:outer), outer

# three levels, with an argument
def a1 = self.a2(2)
def a2(n) = [n, self.a3]
def a3 = [self.class, inner]
p "s".send(:a1), [1].send(:a1)

# in a block, in tail position, two calls in one statement
def blk = [1, 2].map { |v| [v, self.inner] }
p "q".send(:blk)
def tailx(f) = f ? self.inner : self.class
p :z.send(:tailx, true), :z.send(:tailx, false)
p [1.0.send(:outer), "w".send(:outer)]

# a yielding def, a setter, a missing name
def yy = yield(self)
def ycall = self.yy { |o| o.class }
p "r".send(:ycall), ycall
def val=(v)
  @seen = [self.class, v]
end
def setit = (self.val = 5)
def seen = @seen
o = Object.new
o.send(:setit)
p o.send(:seen)
class Q
  def method_missing(n, *a) = [:mm, n]
  def respond_to_missing?(*) = true
end
def mmc = self.not_defined_anywhere
p Q.new.send(:mmc)
