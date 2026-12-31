h = { a: 4, "k" => 6 }
h.delete("k")
v = { "x" => :upcase, 1 => "s" }
v.delete(1)
a = [:upcase, "k"]

p h.each_key.map(&:to_proc).map(&:class)
p v.each_value.map(&:to_proc).map { |f| f.call("m") }
p a.first(1).each_entry.map(&:to_proc)[0].call("m")
p a.first(1).each_slice(1).map { |(k)| k.to_proc.call("m") }
p a.each_cons(2).map { |x, _| x.to_proc.call("m") }
p a.partition { |x| x.is_a?(Symbol) }.first.map(&:to_proc)[0].call("m")
begin
  a.partition { |x| x.is_a?(Symbol) }.last.map(&:to_proc)
rescue NoMethodError => e
  p e.name
end
