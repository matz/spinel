# A bare Kernel-named call written in a method of a BasicObject subclass,
# which has no Kernel: the class's method_missing takes it, as CRuby's lookup
# misses. A subclass that includes Kernel keeps Kernel's functions.
class Prox < BasicObject
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = [:mm, m, a.size]
  def r = raise("no")
  def pu = puts("x")
  def pp1 = p(1)
  def ra = rand
  def fz = frozen?
  def sfz = self.frozen?
  def fr = freeze
  def bg = block_given?
  def wa = warn("w")
  def sl = sleep(0)
  def ca = catch(:x) { 1 }
  def fo = format("%d", 1)
  def lo = loop { break 5 }
  def la = lambda { 1 }
end
pr = Prox.new([1])
p pr.r, pr.pu, pr.pp1, pr.ra, pr.fz, pr.sfz, pr.fr, pr.bg
p pr.wa, pr.sl, pr.ca, pr.fo, pr.lo, pr.la

class WithKernel < BasicObject
  include ::Kernel
  def method_missing(m, *a, &b) = [:mm, m]
  def get = [format("%d", 3), frozen?, zork]
  def bad = raise("no")
end
p WithKernel.new.get
begin
  WithKernel.new.bad
rescue => e
  p e.message
end
