# `send(:new, ...)` on a class under Time, String, Array, Hash or Range builds
# the object as a written `new` does.
class Stamp < Time
end
class Text < String
  def self.make(x) = send(:new, x)
  def self.pub(x) = public_send(:new, x)
end
class List < Array
  def self.make(*a) = self.send(:new, *a)
end
class Table < Hash
end
class Span < Range
end
class Init < String
  def initialize(a) = super(a * 2)
end

p Stamp.send(:new, 2000).year, Stamp.public_send(:new, 2000, 3).month, Stamp.__send__(:new, 2000).class
p Text.send(:new, "ab"), Text.send(:new), Text.send("new", "k").class
p Text.make("m"), Text.pub("p"), Text.make("m").class
p List.send(:new, 2, 0), List.send(:new, 2) { |i| i * 3 }, List.send(:new)
p List.make(2, 1), List.make([4]).class
p Table.send(:new, 5)[1], Table.send(:new) { |h, k| k }[7]
p Span.send(:new, 1, 2), Init.send(:new, "ab")
p Stamp.send(:at, 0).class, List.send(:[], 1, 2).class
begin
  Text.send(:new, 1, 2, 3)
rescue ArgumentError => e
  puts e.class
end
