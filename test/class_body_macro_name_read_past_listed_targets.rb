# A class-body macro of two parameters shares its name with a reader. A call of
# the name with no argument, on a value that may be any of more classes than the
# call plan lists (64), raises ArgumentError before the macro's body runs, so
# the macro's define_method of a parameter's name is no reason to refuse.
module Macros
  def attribute(name, type)
    types[name.to_s] = type
    define_method(name) { @attributes[name.to_s] }
  end
end
class Base
  def self.types = @types ||= {}
  def initialize(h) = @attributes = h
end
class Err
  attr_reader :attribute
  def initialize(a) = @attribute = a
end
class T0 < Base; extend Macros; attribute :f0, :string; end
class T1 < Base; extend Macros; attribute :f1, :string; end
class T2 < Base; extend Macros; attribute :f2, :string; end
class T3 < Base; extend Macros; attribute :f3, :string; end
class T4 < Base; extend Macros; attribute :f4, :string; end
class T5 < Base; extend Macros; attribute :f5, :string; end
class T6 < Base; extend Macros; attribute :f6, :string; end
class T7 < Base; extend Macros; attribute :f7, :string; end
class T8 < Base; extend Macros; attribute :f8, :string; end
class T9 < Base; extend Macros; attribute :f9, :string; end
class T10 < Base; extend Macros; attribute :f10, :string; end
class T11 < Base; extend Macros; attribute :f11, :string; end
class T12 < Base; extend Macros; attribute :f12, :string; end
class T13 < Base; extend Macros; attribute :f13, :string; end
class T14 < Base; extend Macros; attribute :f14, :string; end
class T15 < Base; extend Macros; attribute :f15, :string; end
class T16 < Base; extend Macros; attribute :f16, :string; end
class T17 < Base; extend Macros; attribute :f17, :string; end
class T18 < Base; extend Macros; attribute :f18, :string; end
class T19 < Base; extend Macros; attribute :f19, :string; end
class T20 < Base; extend Macros; attribute :f20, :string; end
class T21 < Base; extend Macros; attribute :f21, :string; end
class T22 < Base; extend Macros; attribute :f22, :string; end
class T23 < Base; extend Macros; attribute :f23, :string; end
class T24 < Base; extend Macros; attribute :f24, :string; end
class T25 < Base; extend Macros; attribute :f25, :string; end
class T26 < Base; extend Macros; attribute :f26, :string; end
class T27 < Base; extend Macros; attribute :f27, :string; end
class T28 < Base; extend Macros; attribute :f28, :string; end
class T29 < Base; extend Macros; attribute :f29, :string; end
class T30 < Base; extend Macros; attribute :f30, :string; end
class T31 < Base; extend Macros; attribute :f31, :string; end
class T32 < Base; extend Macros; attribute :f32, :string; end
class T33 < Base; extend Macros; attribute :f33, :string; end
class T34 < Base; extend Macros; attribute :f34, :string; end
class T35 < Base; extend Macros; attribute :f35, :string; end
class T36 < Base; extend Macros; attribute :f36, :string; end
class T37 < Base; extend Macros; attribute :f37, :string; end
class T38 < Base; extend Macros; attribute :f38, :string; end
class T39 < Base; extend Macros; attribute :f39, :string; end
class T40 < Base; extend Macros; attribute :f40, :string; end
class T41 < Base; extend Macros; attribute :f41, :string; end
class T42 < Base; extend Macros; attribute :f42, :string; end
class T43 < Base; extend Macros; attribute :f43, :string; end
class T44 < Base; extend Macros; attribute :f44, :string; end
class T45 < Base; extend Macros; attribute :f45, :string; end
class T46 < Base; extend Macros; attribute :f46, :string; end
class T47 < Base; extend Macros; attribute :f47, :string; end
class T48 < Base; extend Macros; attribute :f48, :string; end
class T49 < Base; extend Macros; attribute :f49, :string; end
class T50 < Base; extend Macros; attribute :f50, :string; end
class T51 < Base; extend Macros; attribute :f51, :string; end
class T52 < Base; extend Macros; attribute :f52, :string; end
class T53 < Base; extend Macros; attribute :f53, :string; end
class T54 < Base; extend Macros; attribute :f54, :string; end
class T55 < Base; extend Macros; attribute :f55, :string; end
class T56 < Base; extend Macros; attribute :f56, :string; end
class T57 < Base; extend Macros; attribute :f57, :string; end
class T58 < Base; extend Macros; attribute :f58, :string; end
class T59 < Base; extend Macros; attribute :f59, :string; end
class T60 < Base; extend Macros; attribute :f60, :string; end
class T61 < Base; extend Macros; attribute :f61, :string; end
class T62 < Base; extend Macros; attribute :f62, :string; end
class T63 < Base; extend Macros; attribute :f63, :string; end
class T64 < Base; extend Macros; attribute :f64, :string; end
class T65 < Base; extend Macros; attribute :f65, :string; end
def show(x)
  x.attribute
rescue ArgumentError => e
  e.message
end
vals = [Err.new("t"),
        T0, T1, T2, T3, T4, T5, T6, T7, T8, T9, T10,
        T11, T12, T13, T14, T15, T16, T17, T18, T19, T20, T21,
        T22, T23, T24, T25, T26, T27, T28, T29, T30, T31, T32,
        T33, T34, T35, T36, T37, T38, T39, T40, T41, T42, T43,
        T44, T45, T46, T47, T48, T49, T50, T51, T52, T53, T54,
        T55, T56, T57, T58, T59, T60, T61, T62, T63, T64, T65]
vals.each { |v| puts show(v) if v.is_a?(Err) || v == T3 || v == T65 }
p T65.new({ "f65" => 1 }).f65, T0.types
