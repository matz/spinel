class Receiver; end
s = +"x"
begin
  Receiver.new.unknown(s => 1, z: s.replace("y"))
rescue NoMethodError => e
  p e.args[0].keys
end
s = +"x"
begin
  Receiver.new.unknown(s => 1, **{}, z: s.replace("y"))
rescue NoMethodError => e
  p e.args[0].keys
end

begin
  Receiver.new.unknown("a\0b": 1, "a\0c": 2)
rescue NoMethodError => e
  p e.args[0].length
  p e.args[0].values
end
begin
  Receiver.new.unknown("a\0b": 1, "a\0b": 2)
rescue NoMethodError => e
  p e.args[0].length
  p e.args[0].values
end
