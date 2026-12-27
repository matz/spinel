# A Time subclass's object through a Time method that is just `self` is that object.
require "date"
class Time
  def me = self
end
class MyT < Time; def y = year; end
class MyU < MyT; end
class MyV < Time; def to_time = :own; end
module Mx; def me = :mx; end
class MyM < Time; end
MyM.include(Mx)
u = MyU.at(17_000_000)
p u.me.class, u.to_time.class, u.to_time.equal?(u), MyT.at(17_000_000).to_time.y
p MyT.at(5).to_time.class, Time.at(5).to_time.class, Time.at(5).me.class
p MyV.at(0).to_time, MyM.at(0).me
p MyT.instance_methods(false), MyT.instance_method(:me).owner

# a nil slot has no such method, and an undef of the name takes it away
slot = ARGV.empty? ? nil : MyT.at(5)
p((slot.me rescue $!.class))
class Time; def gone = self; end
class MyT; undef gone; end
p((MyT.at(5).gone rescue $!.class))

# a safe call on nil, a subclass's own visibility, and the object as an operand
p((slot&.me).class)
class Time; def shy = self; end
class MyS < Time; private :shy; end
p((MyS.at(5).shy rescue $!.class))
p MyT.at(5).me + 1 == Time.at(6), MyT.at(5).me <=> Time.at(4)
