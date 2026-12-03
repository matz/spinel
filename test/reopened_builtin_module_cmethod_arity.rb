module Math
  def self.twice(x) = x * 2
end
module Process
  def self.twice(x) = x * 2
end

p Math.twice(2)
p Process.twice(3)
begin
  Math.sqrt
rescue ArgumentError => e
  p e.message
end
begin
  Process.kill
rescue ArgumentError => e
  p e.message
end
p Math.sqrt(16.0)
p Process.pid > 0

# a module value beside a Thread: the arm for Process.kill is CRuby's ArgumentError
xs = [Thread.new { sleep }, Process]
w = xs[0]
w.kill
p w.join.class
m = xs[1]
begin
  m.kill
rescue ArgumentError => e
  p e.message
end
