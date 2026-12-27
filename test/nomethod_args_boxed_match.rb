# match on a value that may be a String, a Symbol or another object: the
# other object's NoMethodError carries the arguments the call passed.
o = Object.new
vals = [o, :emi, "ab"]
begin
  vals[0].match(/a/)
rescue NoMethodError => e
  p [e.name, e.args, e.receiver.equal?(o)]
end
begin
  vals[0].match(/b/, 1)
rescue NoMethodError => e
  p [e.name, e.args]
end
pos = 1
begin
  vals[0].match("b", pos)
rescue NoMethodError => e
  p [e.name, e.args]
end
p vals[1].match(/m/)[0]
p vals[2].match(/b/, 1)[0]
p vals[2].match(/a/, 1)
