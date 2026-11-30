# A boxed Hash that gets a new key inside each, each_key, each_value or
# each_pair raises RuntimeError at the next step; a store to a key it
# already has, and an Array that grows, walk on
def t(name)
  yield
  puts "#{name}: no error"
rescue RuntimeError => e
  puts "#{name}: #{e.message}"
end
x = [{1 => :a, 2 => :b}, 1][0]
t("each_key") { x.each_key { |k| x[k + 10] = :x } }
y = [{1 => :a}, 1][0]
t("each") { y.each { |k, v| y[k + 10] = v } }
z = [{1 => :a, 2 => :b}, 1][0]
t("each_value") { z.each_value { |v| z[v.to_s] = v } }
q = [{1 => :a}, 1][0]
t("each_pair") { q.each_pair { |k, v| q[k + 1] = v } }
w = [{1 => :a, 2 => :b}, 1][0]
t("update") { w.each { |k, v| w[k] = :c } }
p w
a = [[1, 2], 1][0]
n = 0
t("array grows") { a.each { |e| a << e if a.size < 5; n += 1 } }
p a, n
