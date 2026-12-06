def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

h = {a: 1, b: 2}
m = {a: :x}
p h.transform_keys(m)
p h.transform_keys({a: :y})
try { h.transform_keys(nil) }
try { h.transform_keys(3) }
try { h.transform_keys("s") }
try { h.dup.transform_keys!(nil) }
x = nil
try { h.transform_keys(x) }
x = m
p h.transform_keys(x)
