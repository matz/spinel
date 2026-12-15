p $~.to_s
/a/ =~ "a"
p $~.to_s
/a/ =~ "b"
p $~.to_s
p [$~.to_s.frozen?, $~.to_s.equal?(nil.to_s)]
begin
  s = $~.to_s
  s << "x"
  p s
rescue FrozenError
  p :frozen
end
p $&
p $~&.to_s
// =~ ""
p [$~.to_s, $~.to_s.frozen?]
