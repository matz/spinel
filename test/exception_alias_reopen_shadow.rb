# Lexical shadowing of builtins and outer builtin aliases inside modules keeps
# local classes and their mixins on struct fields, while unshadowed and rooted
# builtin aliases still lower instance variables to the builtin ivar table.
A = ArgumentError

class A
  def top_tag = @top_tag
  def set_top_tag(v) = (@top_tag = v)
end

class String
  def btag = @btag
  def btag=(v)
    @btag = v
  end
end

module M1
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
  S = String
  class S
    def y = @x
  end
end

module M2
  class A
    def initialize(x) = (@x = x)
    def x = @x
  end
  B = A
  class B
    def y = @x
  end
end

module Mix3
  def y = @x
end

module M3
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
  S = String
  class S
    include Mix3
  end
end

module Mix3b
  def z = @x
end

module M3b
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
  String.include(Mix3b)
end

module Mix3c
  def w = @x
end

module M3c
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
end

class M3c::String
  include Mix3c
end

module M4
  class C1
    def initialize(x) = (@x = x)
    def x = @x
  end
  class C2
    def initialize(x) = (@x = x)
    def x = @x
  end
  A = C1
  A = C2 if false
  B = A
  class B
    def y = @x
  end
end

module M5
  class A
    def initialize(x) = (@x = x)
    def x = @x
  end
  module Inner
    B = A
    class B
      def y = @x
    end
  end
  E = ::ArgumentError
  class E
    def note = @note
    def set_note(v) = (@note = v)
  end
end

module M6
  class String
    def initialize(x) = (@btag = x)
    def x = @btag
  end
  class Sub < String
    def y = @btag
  end
end

module M7
  class String
    def initialize(x) = (@x = x)
    def x = @x
  end
  S = String
  S.class_eval do
    def y = @x
  end
end

module M8
  module Object
    class String
      def initialize(x) = (@x = x)
      def x = @x
    end
  end
  S = Object::String
  class S
    def z = @x
  end
end

module M9
  class_eval <<~SRC
    class String
      def initialize(x) = (@x = x)
      def x = @x
    end
  SRC
  S = String
  class S
    def y = @x
  end
end

module M9b
  module_eval "KE = KeyError; class KE; def ktag = @ktag; def set_ktag(v) = (@ktag = v); end"
end

module M9c
  class_eval <<~SRC
    class ::M9c::String
      def initialize(x) = (@x = x)
      def x = @x
    end
  SRC
  S = String
  class S
    def y = @x
  end
end

module M9d
  class_eval <<~SRC
    module ::M9d
      class String
        def initialize(x) = (@x = x)
        def x = @x
      end
    end
  SRC
  S = String
  class S
    def y = @x
  end
end

E9e = ArgumentError
module M9e
  class_eval <<~SRC
    class ::E9e
      def e9a = @e9a
      def set_e9a(v) = (@e9a = v)
    end
  SRC
end
class E9e
  def e9b = @e9b
  def set_e9b(v) = (@e9b = v)
end

begin
  B13 = ArgumentError
end
class B13
  def b13 = @b13
  def set_b13(v) = (@b13 = v)
end

module M14
  (S14 = ArgumentError)
end
class M14::S14
  def b14 = @b14
  def set_b14(v) = (@b14 = v)
end

begin
  1
ensure
  B15 = KeyError
end
class B15
  def b15 = @b15
  def set_b15(v) = (@b15 = v)
end

begin
  B16 = ArgumentError
rescue
end
class B16
  def b16 = @b16
  def set_b16(v) = (@b16 = v)
end

class MyC10
  def initialize(x) = (@x = x)
  def x = @x
end
if false
  MyC10 = ArgumentError
end

class Rebind11
  def initialize(x) = (@x = x)
  def x = @x
end
o11 = Rebind11.new(10)
Rebind11 = ArgumentError
class Rebind11
  def ry = @ry
  def set_ry(v) = (@ry = v)
end

module N12
  E = ArgumentError
end
module M12
  class N12::E
    def qtag = @qtag
    def set_qtag(v) = (@qtag = v)
  end
end

module M12b
  module N12
    class E
      def initialize(x) = (@x = x)
      def x = @x
    end
  end
  class N12::E
    def y = @x
  end
end

o1 = M1::S.new(123)
p [o1.x, o1.y]

o2 = M2::B.new(456)
p [o2.x, o2.y]

o3 = M3::S.new(789)
p [o3.x, o3.y]

o3b = M3b::String.new(790)
p [o3b.x, o3b.z]

o3c = M3c::String.new(791)
p [o3c.x, o3c.w]

o4 = M4::B.new(321)
p [o4.x, o4.y]

o5 = M5::Inner::B.new(654)
p [o5.x, o5.y]

o6 = M6::Sub.new(888)
p [o6.x, o6.y]

o7 = M7::S.new(999)
p [o7.x, o7.y]

o8 = M8::Object::String.new(111)
p [o8.x, o8.z]

o9 = M9::S.new(555)
p [o9.x, o9.y]

ke = KeyError.new("k")
ke.set_ktag("eval")
ke.set_b15(15)
p [ke.message, ke.ktag, ke.b15]

o9c = M9c::S.new(55)
p [o9c.x, o9c.y]

o9d = M9d::S.new(66)
p [o9d.x, o9d.y]

p MyC10.new(77).x
p o11.x

o12b = M12b::N12::E.new(44)
p [o12b.x, o12b.y]

ae = ArgumentError.new("ok")
ae.set_top_tag("top")
ae.set_note("rooted")
ae.set_qtag("qual")
ae.set_ry(99)
ae.set_e9a(91)
ae.set_e9b(92)
ae.set_b13(13)
ae.set_b14(14)
ae.set_b16(16)
p [ae.message, ae.top_tag, ae.note, ae.qtag, ae.ry, ae.e9a, ae.e9b, ae.b13, ae.b14, ae.b16]

s = +"hi"
s.btag = "str"
p s.btag
