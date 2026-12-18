h = {a: 1, b: 2}
begin
  h.transform_keys! do |k|
    begin
      next :c if k == :a
      next :d
    ensure
      p h
      raise "stop" if k == :b
    end
  end
rescue RuntimeError => e
  p e.message
end
p h
h = {a: 1, b: 2}
p(h.transform_keys! do |k|
  begin
    next :c if k == :a
    break :done
  ensure
    p h
  end
end)
p h

h = {a: 1, b: 2}
exits = [:done]
p(h.transform_keys! do |k|
  next :x if k == :a
  break *exits
end)
p h

# The rescue finishes normally, replacing the abandoned break.
h = {a: 1, b: 2}
p(h.transform_keys! do |k|
  next :x if k == :a
  begin
    begin
      break :done
    ensure
      raise "stop"
    end
  rescue RuntimeError
    :y
  end
end)
p h
