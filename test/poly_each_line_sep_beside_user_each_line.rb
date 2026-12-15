class P
  def each_line
    yield "p"
  end
end

class Q
  def each_line(sep = "\n")
    yield "q#{sep.inspect}"
    self
  end
  def inspect = "#<Q>"
end

h = { a: "x\ny\n", b: P.new, c: Q.new, d: "a,b" }
s = h[:a]
s.each_line("\n") { |line| p line }
h[:d].each_line(",") { |line| p line }
h[:c].each_line(",") { |line| p line }
h[:c].each_line { |line| p line }
h[:b].each_line { |line| p line }
begin
  h[:b].each_line("\n") { |line| p line }
rescue ArgumentError => e
  p e.message
end
def sep
  puts "sep"
  "\n"
end
h[:a].each_line(sep) { |line| p line }
h[:c].each_line(sep) { |line| p line }
r = h[:a].each_line("\n") { |line| p line.size }
p r
r = h[:c].each_line("y") { |line| p line }
p r
[:a, :b, :c, :d].each do |k|
  v = h[k]
  begin
    v.each_line("\n") { |line| p [k, line] }
  rescue ArgumentError => e
    p [k, e.message]
  end
  v.each_line { |line| p [k, line] }
end
