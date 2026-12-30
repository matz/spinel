# What const_set of a computed name checks first: the name, then the frozen receiver.
module Reg; end
def nm(s) = s.dup
["foo", "A b", "", "A::B", "::A", "9A", "A\n", "a?", "A=", "_A"].each do |s|
  begin
    r = Reg.const_set(nm(s), 1)
    p [s, r]
  rescue NameError => e
    p [s, e.class, e.message, e.receiver]
  end
  begin
    r = Reg.const_set(nm(s).to_sym, 2)
    p [s, r]
  rescue NameError => e
    p [s, e.class, e.message, e.receiver]
  end
end
[1, nil, 2.5, [:A]].each do |x|
  begin
    p Reg.const_set(x, 1)
  rescue TypeError => e
    p e.message
  end
end
Reg.freeze
begin
  Reg.const_set(nm("Zed"), 1)
rescue => e
  p e.class, e.message
end
class Kls; end
Kls.freeze
begin
  Kls.const_set(nm("Zed"), 1)
rescue FrozenError => e
  p e.message, e.receiver
end
