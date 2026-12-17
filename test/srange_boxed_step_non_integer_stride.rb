# step with a block and a stride that is no Integer on a String Range held
# in a slot that may also hold an Integer walks or raises as CRuby does.
r = ("a".."e")
r = 7 if ARGV.size > 99
begin
  r.step(1.5) { |s| print s }
rescue => e
  p [e.class, e.message]
end
r.step(2) { |s| print s }
puts
r = ("a".."aaa")
r = 7 if ARGV.size > 99
r.step("a") { |s| print s, " " }
puts
q = (:a..:e)
q = 7 if ARGV.size > 99
begin
  q.step(1.5) { |s| print s }
rescue => e
  p [e.class, e.message]
end
w = ("a"..)
w = 7 if ARGV.size > 99
w.step("b") { |s| print s, " "; break if s.size > 3 }
puts
z = ("a".."e")
z = 7 if ARGV.size > 99
p z.step(2) { }
begin
  z.step(nil) { }
rescue => e
  p [e.class, e.message]
end
y = ("a".."aa")
y = 7 if ARGV.size > 99
p y.step("a") { |s| print s, ";" }
v = (:a..)
v = 7 if ARGV.size > 99
begin
  v.step(0.5) { |s| p s }
rescue NoMethodError => e
  p e.message
end
