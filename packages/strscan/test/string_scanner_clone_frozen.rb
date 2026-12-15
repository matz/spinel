# StringScanner#clone keeps the receiver's frozen state, or takes the one
# `freeze:` names; dup answers an unfrozen copy.
require "strscan"

s = StringScanner.new("abc def")
s.scan(/\w+/)
s.freeze
c = s.clone
p c.frozen?
p c.pos
p s.dup.frozen?
p s.clone(freeze: false).frozen?
p s.clone(freeze: true).frozen?
p StringScanner.new("x").clone.frozen?
p StringScanner.new("x").clone(freeze: true).frozen?
v = [true, false, nil][1]
p s.clone(freeze: v).frozen?
c2 = s.clone(freeze: false)
p c2.scan(/ /)
p c2.pos

x = [s, nil][0]
p x.clone.frozen?
y = [s, nil][1]
p y.clone
begin
  y.clone(freeze: false)
rescue ArgumentError => e
  p e.message
end
