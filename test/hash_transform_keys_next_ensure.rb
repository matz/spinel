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
