# to_s and to_str of a String subclass instance held in a local that may
# also hold another class answer a new String, not the instance.
class MyS < String; end
m = MyS.new("m")
m = 1 if ARGV.size > 99
s = m.to_s
s << "!"
p m, s, s.class
t = m.to_str
t << "?"
p m, t, t.class
f = MyS.new("fz").freeze
f = 2 if ARGV.size > 99
u = f.to_s
p u, u.frozen?, u.class
w = "plain"
w = 3 if ARGV.size > 99
p w.to_s.equal?(w), w.to_str.equal?(w)
n = 5
n = MyS.new("x") if ARGV.size > 99
begin
  n.to_str
rescue NoMethodError => e
  p e.class
end
p n.to_s
