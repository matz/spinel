# A constant written over a class that a nested module declares, where the
# write cannot run, is that module's alone: the top-level namesake keeps its
# own value.
module Zed
  def self.d = 9
end

module A
  begin
    class Zed
      def self.d = 1
    end
  rescue LoadError
    Zed = Object
  end
end

class Top
  def self.d = 9
end

class B
  begin
    class Top
      def self.d = 1
    end
  rescue LoadError
    Top = 3
  end
  def read = [Top.d, ::Top.d]
end

module D
  Zed = 5
  p Zed
end

p Zed, Zed.d
p A::Zed.d, defined?(A::Zed), A.const_get(:Zed).d
p B.new.read, Top, Top.d, B.const_get(:Top).d
p D::Zed

# `||=` behind the declared class evaluates nothing
module E
  class Zed; end
  Zed ||= (puts "ran"; Object)
end

module F
  class Zed; end
  Zed ||= raise("unused")
end

p Zed, E::Zed, F::Zed
