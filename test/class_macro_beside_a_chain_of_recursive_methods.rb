# A class-body macro beside a long chain of methods, each calling itself
# and then the next, the last one writing an instance variable. What each
# may do is asked from what it was found to do at least, not from nothing
# each time the one before it is asked again: that took three times as long
# for each method more in the chain.
module Macros
  def attribute(name)
    define_method(name) { "#{name}!" } if @on
  end
  def on! = @on = true
end
class Walk
  def initialize = @seen = 0
  def m0(n)
    m0(n - 1) if n > 0
    m1(n)
  end
  def m1(n)
    m1(n - 1) if n > 0
    m2(n)
  end
  def m2(n)
    m2(n - 1) if n > 0
    m3(n)
  end
  def m3(n)
    m3(n - 1) if n > 0
    m4(n)
  end
  def m4(n)
    m4(n - 1) if n > 0
    m5(n)
  end
  def m5(n)
    m5(n - 1) if n > 0
    m6(n)
  end
  def m6(n)
    m6(n - 1) if n > 0
    m7(n)
  end
  def m7(n)
    m7(n - 1) if n > 0
    m8(n)
  end
  def m8(n)
    m8(n - 1) if n > 0
    m9(n)
  end
  def m9(n)
    m9(n - 1) if n > 0
    m10(n)
  end
  def m10(n)
    m10(n - 1) if n > 0
    m11(n)
  end
  def m11(n)
    m11(n - 1) if n > 0
    m12(n)
  end
  def m12(n)
    m12(n - 1) if n > 0
    m13(n)
  end
  def m13(n)
    m13(n - 1) if n > 0
    m14(n)
  end
  def m14(n)
    m14(n - 1) if n > 0
    m15(n)
  end
  def m15(n)
    m15(n - 1) if n > 0
    m16(n)
  end
  def m16(n)
    m16(n - 1) if n > 0
    m17(n)
  end
  def m17(n)
    m17(n - 1) if n > 0
    m18(n)
  end
  def m18(n)
    m18(n - 1) if n > 0
    m19(n)
  end
  def m19(n)
    m19(n - 1) if n > 0
    m20(n)
  end
  def m20(n)
    m20(n - 1) if n > 0
    m21(n)
  end
  def m21(n)
    m21(n - 1) if n > 0
    m22(n)
  end
  def m22(n)
    m22(n - 1) if n > 0
    m23(n)
  end
  def m23(n)
    m23(n - 1) if n > 0
    m24(n)
  end
  def m24(n)
    m24(n - 1) if n > 0
    @seen += n
  end
end
class Post
  extend Macros
  on!
  attribute :title
  def self.go = Walk.new.m0(0)
  go
end
p Post.instance_methods(false)
p Post.go
