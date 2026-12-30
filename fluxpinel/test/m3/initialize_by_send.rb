# the builtin initialize by a send, and by name from a method of the object
class Plain
  def again = initialize
end
p Object.new.send(:initialize), Plain.new.__send__(:initialize), Plain.new.again
class Twice < StandardError; end
e = Twice.allocate
e.send(:initialize, "msg")
p e.message
Pair = Struct.new(:a, :b)
x = Pair.allocate
x.send(:initialize, 1, 2)
p x
begin
  Plain.new.initialize
rescue NoMethodError => e
  puts e.message
end
p e.send(:initialize, "new").equal?(e), e.message
p x.send(:initialize, 3, 4), x
class List < Array; end
a = List.allocate
p a.send(:initialize, 2) { |i| i }.equal?(a), a
class Own
  def initialize = :own
end
p Own.new.send(:initialize)
begin
  Object.new.send(:initialize, 1)
rescue ArgumentError => e
  puts e.message
end
begin
  Plain.new.public_send(:initialize)
rescue NoMethodError => e
  puts e.message
end
class Dict < Hash; end
h = Dict.allocate
p h.send(:initialize, 9).equal?(h), h[:missing]
class Text < String; end
s = Text.allocate
p s.send(:initialize, "abc").equal?(s), s
