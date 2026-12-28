# A method of Object's that answers an Integer or Float that may be nil, called
# on an object of the program's: the nil is the call's answer.
Pt = Struct.new(:member, :rate)
class Box
  attr_accessor :size
end
class Lid < Box
  def of_size = 40
end
class Object
  def of_member = member()
  def of_size = size
  private def of_rate = rate
end
p Pt.new(6, 1.5).of_member, Pt.new(nil, nil).of_member
p Pt.new(6, 1.5).send(:of_rate), Pt.new(nil, nil).send(:of_rate)
x = Pt.new(nil, nil).of_member
p x.nil?, x || 5
p Pt.new(7, 1.5).of_member + 1
b = Box.new
p b.of_size
b.size = 3
p b.of_size, Lid.new.of_size
begin
  Pt.new(nil, nil).of_member + 1
rescue NoMethodError => e
  puts e.message
end
