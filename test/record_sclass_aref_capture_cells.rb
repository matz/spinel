# Version-cell dispatch on Struct/Data classes for method-body `class << K`
# (including constant paths and `class << self` in builder blocks), late `[]`
# overrides (including mismatched arity and independent `new`), method-body
# instance defs, and Method captures of body-defined class methods.

S1 = Struct.new(:a, :b)
def S1.new(a, b = nil) = [:custom_new, a, b]
l1 = -> { S1[1] }
p l1.call
def S1.[](a, b) = [:custom_aref, a, b]
p((l1.call rescue :ae))
p S1[1, 2]
p S1.new(3, 4)

D1 = Data.define(:v)
def define_data_aref
  def D1.[](v) = [:data_aref, v]
end
p D1[7]
define_data_aref
p D1[7]

module Holder
  D2 = Data.define(:v)
  NIL_STR = (ARGV.size == 999 ? "hi" : nil)
  POLY_VAL = (ARGV.size == 999 ? "hi" : 42)
  EXC_VAL = StandardError.new("x")
end
def define_holder_sclass
  class << Holder::D2
    def k = :holder_mk
  end
  nil
end
p Holder::D2.respond_to?(:k), defined?(Holder::D2.k)
p Holder::NIL_STR.respond_to?(:upcase), Holder::POLY_VAL.respond_to?(:upcase), Holder::EXC_VAL.respond_to?(:key)
define_holder_sclass
p Holder::D2.respond_to?(:k), defined?(Holder::D2.k), Holder::D2.k

S2 = Struct.new(:v) do
  def make_inner
    def inner = :ok_inner
  end
  def self.setup
    class << self
      def k = :s2_mk
    end
  end
end
class S2Sub < S2; end
p S2.respond_to?(:k), S2Sub.respond_to?(:k)
S2Sub.setup
p S2.respond_to?(:k), S2Sub.respond_to?(:k), S2Sub.k

s2 = S2.new(9)
p s2.respond_to?(:inner)
s2.make_inner
p s2.respond_to?(:inner), s2.inner

D3 = Data.define(:x)
def define_d3_k
  class << D3
    def k = :d3_mk
  end
end
p((D3.method(:k) rescue $!.class))
define_d3_k
p D3.method(:k).call

C1 = Class.new do
  def self.setup
    class << self
      def k = :c1_mk
    end
  end
end
p C1.respond_to?(:k)
C1.setup
p C1.respond_to?(:k), C1.k

class String; end
module BuiltinAliasHolder
  Str = String
end
p [String.respond_to?(:try_convert), BuiltinAliasHolder::Str.respond_to?(:try_convert)]
