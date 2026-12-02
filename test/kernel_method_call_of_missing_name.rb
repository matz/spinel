# A call with arguments or parentheses, in a method of a `module Kernel`
# reopening, of a name nothing defines raises NoMethodError naming self when
# the method runs, in a block too; a program that never runs it builds.
# `Kernel.m` runs the method with the Kernel module as self.
class C; end
class B
  def method_missing(n, *a) = [:mm, n, a]
end
module Kernel
  def k1 = go(1)
  def k0 = go()
  def kn(x) = [x, gone(x, 2)]
  def kq = never_called(1)
  def kwrap = yield
  def keach = [1].map { go(2) }
  def kyield = kwrap { go() }
  def kself = self
end
module Kernel
  module_function
  def kf = go(3)
end

def show
  p yield
rescue NoMethodError => e
  p [e.class, e.message]
end

[C.new, 5, nil, "s"].each do |o|
  %i[k1 k0].each { |m| show { o.send(m) } }
  show { o.kn("a") }
end
show { k1 }
show { kn("b") }
show { B.new.keach }
show { B.new.kyield }
show { C.new.keach }
show { C.new.kyield }
show { B.new.send(:kf) }
show { kf }
show { Kernel.kf }
show { Kernel.kself }
