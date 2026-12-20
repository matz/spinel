# spinel: gc-stress
# A conflict block can capture the source that update is iterating.
h = {"a" => "b", "b" => "c"}
s = {"a" => "b", "b" => "c"}
begin
  h.update(*[s]) do |key, old, value|
    s.replace({"c" => value})
    value
  end
rescue RuntimeError => e
  p e.message
end
p h, s

def first_conflict
  target = {"a" => "old", "b" => "next"}
  source = {"a" => "new", "c" => "other"}
  target.merge!(*[source]) do |key, old, value|
    return [key, old, value] if old != value
    source.replace({key => value})
    old
  end
  :miss
end
p first_conflict

def merge_values
  target = {"a" => "b", "b" => "c"}
  source = {"a" => "b", "b" => "c"}
  calls = 0
  target.update(*[source]) do |key, old, value|
    calls += 1
    source.replace({key => value}) if old != value
    [old, value]
  end
  p calls, target
end
merge_values

# The whole update owns the break destination, even for one source.
target = {"a" => "b", "b" => "c"}
other = {"a" => "d", "b" => "e"}
p target.update(*[other]) { |k, old, value| other.replace({k => value}) if old == value; break :ok }
p target

# A boxed source can inject different values and the block can return
# a third kind. A forwarded block still closes over its caller.
def update(target, source, &block)
  target.update(source, &block)
end
def captured
  h = {"a" => 1, "b" => 2}
  s = {"a" => "right", :c => 3}
  n = 0
  p update(h, s) { |k, old, value| n += 1; [k, old, value] }
  p n
end
captured

strings = {"a" => "b", "b" => "c"}
boxed = [{"a" => 42, "b" => 3}, 0].first
p strings.update(boxed) { |_, old, value| [old, value] }
