require_relative "hashfilter"

h = {a: 1, b: 2, c: 3}
p HashFilter.delete_if(h) { |k, v| v == 2 || k == :c }.equal?(h)
p h
begin
  HashFilter.delete_if({a: 1}.freeze) { true }
rescue FrozenError => e
  p e.class
end
other = {x: 1, y: 2}
enum = HashFilter.delete_if(other)
p enum.class, enum.size
p enum.each { |k, v| k == :x }
p other

values = {a: 1, b: 2, c: 3}
begin
  HashFilter.delete_if(values) do |k, v|
    raise "stop" if v == 2
    true
  end
rescue RuntimeError => e
  p e.message
end
p values
