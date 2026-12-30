# A class that a later statement extends: a call in a method that runs before
# the extend and again after it gets the class's own answer first, an
# inherited method, a NoMethodError or none, and the module's from then on.
class Base
  def self.go(a) = [:base, a]
end
class Kid < Base; end
class Lone; end
class Again; end
class Miss; end
module Go
  def go(a) = [:mod, name, defined?(super) ? super : a]
end
module Ghost
  def method_missing(n, *a) = [:ghost, name, n, a]
  def respond_to_missing?(n, p = false) = true
end
module Hooked
  def self.included(k) = k.extend(Ghost)
end
class Late; end

def pick(i) = [Base, Kid, Lone, Again][i]
def try
  yield
rescue NoMethodError
  :none
end
def show
  p try { Kid.go(1) }, try { Lone.go(2) }, try { Again.go(3) }
  p (0..3).map { |i| try { pick(i).go(i) } }
  p try { Miss.zork(4) }, try { Late.zork(5) }, try { [Miss, Late][0].zork(6) }
end

show
Kid.extend(Go)
Lone.extend(Go)
show
class Again
  extend Go
end
Miss.extend(Ghost)
class Late
  include Hooked
end
show
class Base
  def self.go(a) = [:base2, a]
end
show
