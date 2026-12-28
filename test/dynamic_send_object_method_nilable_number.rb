# A send by a run-time name, on an object, of a method of Object's that answers
# an Integer or Float that may be nil.
Pt = Struct.new(:member, :rate)
class Box
  attr_accessor :size
end
class Object
  private def of_member = member()
  private def of_rate = rate
  private def two = 2
  def of_size = size
end
names = ["of_member", "of_rate", "two"]
[Pt.new(6, 1.5), Pt.new(nil, nil)].each do |pt|
  names.each { |n| p pt.send(n) }
end
x = Pt.new(7, 0.5).send(names.first)
p x + 1
b = Box.new
p b.public_send(["of_size", "to_s"].first)
b.size = 3
p b.public_send(["of_size", "to_s"].first)
begin
  b.public_send(names.last)
rescue NoMethodError => e
  puts e.message.sub(/#<Box.*>/, "Box")
end

class Object
  private def half_of(x) = (x.odd? ? nil : x / 2)
end
half = ["half_of", "two"].first
[3, "s", :t].each { |v| p v.send(half, 4), v.send(half, 3) }
begin
  3.public_send(half, 4)
rescue NoMethodError => e
  puts e.message
end
