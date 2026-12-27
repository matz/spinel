class Box; end
class Other
  def Box.new = yield
end
p Box.new { 7 }

class Tin; end
class Other
  class << Tin
    def new = yield
  end
end
p Tin.new { 8 }

class Can; end
class Other
  Can.define_singleton_method(:new) { |&b| b.call }
end
p Can.new { 9 }

class Jar; end
class Other
  Jar.class_eval do
    def initialize = yield
  end
end
Jar.new { puts "jar" }

class UsesBlock
  def initialize = yield
end
module A; class K; end; end
module B; end
B::K = UsesBlock
B::K.new { puts "path" }

module A; class L; end; end
module C; end
C::L ||= UsesBlock
C::L.new { puts "path or" }

module A; class M; end; class N; end; end
module D; end
D::M, D::N = UsesBlock, 1
D::M.new { puts "path target" }

module A; class P; end; end
module E; end
E.const_set(:P, UsesBlock)
E::P.new { puts "const_set" }

class Plain
  class << self
    def new = super
  end
end
p Plain.new { raise "ran" }.class
