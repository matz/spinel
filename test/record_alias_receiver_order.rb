def call
  Row.saved(puts(:arg))
end
begin
  call
rescue NameError => e
  p e.name
end
Row = Struct.new(:x)
class << Row
  alias saved []
end
p call.x
