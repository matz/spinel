# A Method of an accessor a method gives its own self, after a def of the
# object's own has replaced the accessor.
class Base
  def y = "base y"
end
class Holder < Base
  def open_y
    class << self; attr_accessor :y; end
    self
  end
end
class Lower < Holder
  def y = "lower y"
end
p Lower.new.y

obj = Holder.new
obj.open_y
obj.y = "acc"
held = obj.method(:y)
boxed = [held, 0]
loose = [held.unbind, 0]
def obj.y = "def y"

# super_method is the parent's, not the def's
p held.super_method.call
p boxed[0].super_method.call
def parent_of(m)
  up = m.super_method
  up && up.call
end
p parent_of(held)

# bound again, it is still the accessor
p held.unbind.bind(obj).call
p held.unbind.bind_call(obj)
p boxed[0].unbind.bind(obj).call
p loose[0].bind(obj).call
p loose[0].bind_call(obj)
either = ARGV.size > 5 ? obj.method(:open_y) : held
p either.call
p obj.y, held == boxed[0]

# every name a def replaces is noted, however many there are
class Many
  def open_all
    @r0, @r31, @r32 = 0, 31, 32
    class << self
      attr_reader :r0, :r1, :r2, :r3, :r4, :r5, :r6, :r7, :r8, :r9, :r10, :r11, :r12, :r13, :r14, :r15, :r16, :r17, :r18, :r19, :r20, :r21, :r22, :r23, :r24, :r25, :r26, :r27, :r28, :r29, :r30, :r31, :r32
    end
    self
  end
end
m0 = Many.new
m0.open_all
box0 = [m0, 0]
def m0.r0 = 100
m1 = Many.new
m1.open_all
box1 = [m1, 0]
def m1.r1 = 101
m2 = Many.new
m2.open_all
box2 = [m2, 0]
def m2.r2 = 102
m3 = Many.new
m3.open_all
box3 = [m3, 0]
def m3.r3 = 103
m4 = Many.new
m4.open_all
box4 = [m4, 0]
def m4.r4 = 104
m5 = Many.new
m5.open_all
box5 = [m5, 0]
def m5.r5 = 105
m6 = Many.new
m6.open_all
box6 = [m6, 0]
def m6.r6 = 106
m7 = Many.new
m7.open_all
box7 = [m7, 0]
def m7.r7 = 107
m8 = Many.new
m8.open_all
box8 = [m8, 0]
def m8.r8 = 108
m9 = Many.new
m9.open_all
box9 = [m9, 0]
def m9.r9 = 109
m10 = Many.new
m10.open_all
box10 = [m10, 0]
def m10.r10 = 110
m11 = Many.new
m11.open_all
box11 = [m11, 0]
def m11.r11 = 111
m12 = Many.new
m12.open_all
box12 = [m12, 0]
def m12.r12 = 112
m13 = Many.new
m13.open_all
box13 = [m13, 0]
def m13.r13 = 113
m14 = Many.new
m14.open_all
box14 = [m14, 0]
def m14.r14 = 114
m15 = Many.new
m15.open_all
box15 = [m15, 0]
def m15.r15 = 115
m16 = Many.new
m16.open_all
box16 = [m16, 0]
def m16.r16 = 116
m17 = Many.new
m17.open_all
box17 = [m17, 0]
def m17.r17 = 117
m18 = Many.new
m18.open_all
box18 = [m18, 0]
def m18.r18 = 118
m19 = Many.new
m19.open_all
box19 = [m19, 0]
def m19.r19 = 119
m20 = Many.new
m20.open_all
box20 = [m20, 0]
def m20.r20 = 120
m21 = Many.new
m21.open_all
box21 = [m21, 0]
def m21.r21 = 121
m22 = Many.new
m22.open_all
box22 = [m22, 0]
def m22.r22 = 122
m23 = Many.new
m23.open_all
box23 = [m23, 0]
def m23.r23 = 123
m24 = Many.new
m24.open_all
box24 = [m24, 0]
def m24.r24 = 124
m25 = Many.new
m25.open_all
box25 = [m25, 0]
def m25.r25 = 125
m26 = Many.new
m26.open_all
box26 = [m26, 0]
def m26.r26 = 126
m27 = Many.new
m27.open_all
box27 = [m27, 0]
def m27.r27 = 127
m28 = Many.new
m28.open_all
box28 = [m28, 0]
def m28.r28 = 128
m29 = Many.new
m29.open_all
box29 = [m29, 0]
def m29.r29 = 129
m30 = Many.new
m30.open_all
box30 = [m30, 0]
def m30.r30 = 130
m31 = Many.new
m31.open_all
box31 = [m31, 0]
def m31.r31 = 131
m32 = Many.new
m32.open_all
box32 = [m32, 0]
def m32.r32 = 132
p m0.r0, box0[0].r0
m0.open_all
p m0.r0, box0[0].r0
p m31.r31, box31[0].r31
m31.open_all
p m31.r31, box31[0].r31
p m32.r32, box32[0].r32
m32.open_all
p m32.r32, box32[0].r32
p m32.dup.class, m32.r32
