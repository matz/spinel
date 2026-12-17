Row = Struct.new(:x)
class << Row
  alias saved []
  closed = private :saved
  p closed
end
p Row.send(:saved, 4).x
begin
  p Row.public_send(:saved, 4)
rescue NoMethodError => e
  p e.name
end
