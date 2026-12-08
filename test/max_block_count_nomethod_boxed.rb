# max(n) and min(n) with a block sort the receiver's elements: on a value
# with no max, a String, the NoMethodError names max (or min), not the
# to_a the sort reads the elements by.
def mx(t, *a, &b) = t.max(*a, &b)
def mn(t, *a, &b) = t.min(*a, &b)
def pick(n) = n == 0 ? [3, 1, 2] : "hello"
def t(l)
  p yield
rescue => e
  puts "#{l}: #{e.class}: #{e.message}"
end
2.times do |i|
  x = pick(i)
  t("mx") { mx(x) }
  t("mx2b") { mx(x, 2) { |p, q| q <=> p } }
  t("mn2b") { mn(x, 2) { |p, q| q <=> p } }
  t("mnb") { mn(x) { |p, q| q <=> p } }
end
