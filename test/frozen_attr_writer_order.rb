class Record
  attr_accessor :n, :name
end

r = Record.new
r.n = 5
r.name = "old"
begin
  p (r.n = (p :right; r.freeze; 4))
rescue => e
  p e.class
end
p r.n
begin
  r.name = (p :right; GC.start; "other")
rescue => e
  p e.class
end
p r.name
begin
  r.n += (p :divide; 1 / 0)
rescue => e
  p e.class
end
p r.n

s = Record.new
s.n = 4
begin
  s.n += (p :add; s.freeze; 1)
rescue => e
  p e.class
end
p s.n
t = Record.new
t.name = +"before"
t.name << "!"
t.freeze unless ARGV.empty?
begin
  p (t.name = nil.missing)
rescue => e
  p e.class
end
p t.name
