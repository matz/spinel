# +s on a frozen String subclass instance held in a slot of several types
# copies it with its class, unfrozen; a plain frozen String's copy is a String.
class Buf < String
end
class Tail < Buf
end
f = Buf.new("x").freeze
g = [f].first
p (+g).class, (+g).frozen?, (+g).equal?(g), +g
t = [Tail.new("t").freeze, "plain".freeze, Buf.new("open")]
t.each { |s| u = +s; p [u.class, u.frozen?, u.equal?(s), u] }
