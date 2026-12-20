def combine(obj, source, stop)
  result = obj.update(source) do |key, old, incoming|
    break [old, incoming] if key == stop
    incoming
  end
  p result, obj
end
combine({"a" => 1, "b" => 2}, {"a" => 3, "b" => 4, "c" => 5}, "b")
combine({"x" => "x"}, {"x" => "y", "z" => "z"}, "a")
