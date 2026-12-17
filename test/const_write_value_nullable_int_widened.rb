# A constant written as an Integer-or-nil value inside an expression, in a
# class or module body or into a local: the slot is boxed, the value follows.
class Body
  (ARGV.size < 100 ? (Z = (ARGV.size > 99 ? 42 : nil)) : nil)
end
p Body::Z
class Body2
  def self.f = ARGV.size > 99 ? 42 : nil
  (ARGV.size < 100 ? (Y = f) : 3)
  x = (ARGV.size < 100 ? (W = f) : 3)
  p x
end
p Body2::Y, Body2::W
module Mod
  v = (Q = (ARGV.size > 99 ? 7 : nil))
  p v
  class << self
    p((R = (ARGV.size > 99 ? 8 : nil)))
  end
end
p Mod::Q
class Body3
  def self.g(v) = v ? 42 : nil
  y = (ARGV.size < 100 ? (V = g(true)) : 3)
  p y, (y || 0) + 1
end
p Body3::V
def h = ARGV.size > 99 ? 42 : nil
z = (ARGV.size < 100 ? (T = h) : 3)
p z
