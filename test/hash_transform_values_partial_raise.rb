h = {a: 1, b: 2}
begin
  h.transform_values! { |v, unused| raise "stop" if v == 2; v * 10 }
rescue RuntimeError
  p h
end
