def endpoint(i)
  p i
  [i, "s", nil][0]
end

def cut(x)
  x.slice!(endpoint(0)..endpoint(1))
end

def tail(x)
  x.slice!((endpoint(-2)...endpoint(-1)))
end

[[1, 2, 3], [1, "b", nil], +"abc"].each do |a|
  p cut(a), a
end
[[1, 2, 3], +"abc"].each do |a|
  p tail(a), a
end
begin
  cut([1, 2].freeze)
rescue FrozenError => e
  p e.class
end
