# A method hook that returns before its define_method by a computed name builds and runs. The call is
# refused where it runs (NotImplementedError), and the def that fired the hook stands
class K
  def self.method_added(m)
    return unless m == :zzz
    define_method(:"w_#{m}") { 5 }
  end
  def q = 1
  attr_reader :r
  alias s q
end
p K.new.q, K.new.s, K.new.r

class Struct
  def self.method_added(m)
    return unless m == :zzz
    define_method(:"w_#{m}") { 5 }
  end
end
class V < Struct.new(:a)
  def q = 2
end
p V.new(1).a, V.new(1).q

D = Data.define(:a) do
  def self.method_added(m)
    return unless m == :zzz
    self.define_method(:"w_#{m}") { 5 }
  end
  def q = 3
end
p D.new(1).q

C = Class.new do
  def self.method_added(m)
    define_method("w_#{m}") { 5 } if m == :zzz
  end
  def q = 4
end
p C.new.q

o = Object.new
class << o
  def singleton_method_added(m)
    return if m
    self.class.define_method(:"w_#{m}") { 5 }
  end
end
def o.t = 6
p o.t

class R
  def self.method_added(m)
    return if m == :quiet || m.start_with?("w_")
    define_method(:"w_#{m}") { 5 }
  end
  begin
    def loud = 7
  rescue NotImplementedError => e
    # CRuby defines w_loud; spinel raises here
  end
  def quiet = 8
end
p R.new.loud, R.new.quiet
