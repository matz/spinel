# A frozen Array raises only if delete would remove an element.
a = [1, nil].freeze
[2, 1, nil].each do |v|
  begin
    p a.delete(v)
  rescue FrozenError => e
    p e.class
  end
end
p a

# Backtraces keep their typed String storage through a boxed receiver.
class Needle
  def to_str = "needle"
  def ==(other) = other == "needle"
end
begin
  raise "oops"
rescue RuntimeError => error
  trace = error.backtrace
end
trace.clear
trace.push(nil, "needle", nil, "keep")
p trace.delete(nil), trace
p trace.delete(Needle.new), trace
trace.push(nil, "needle").freeze
[1, nil, Needle.new].each do |key|
  begin
    p trace.delete(key)
  rescue FrozenError => error
    p error.class
  end
end
p trace
