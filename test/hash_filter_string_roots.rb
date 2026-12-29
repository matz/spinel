# spinel: gc-stress
h = {"a" => "one".dup, "b" => "two".dup, "c" => "three".dup}
h.keep_if do |key, value|
  next true if key == "b"
  h.delete(key)
  key = key + "!"
  value = value.upcase
  GC.start
  puts key + value
  false
end
p h
