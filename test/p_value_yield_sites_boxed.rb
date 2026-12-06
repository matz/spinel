# `p yield` as the value of a begin/rescue in a yielding method spliced at
# each site: one site's block answers an Integer, another's an Array, so the
# begin's value is boxed, and p hands on its argument boxed too.
def mx0(t) = t.max
def mx1(t, n) = t.max(n)
def pick(n) = n == 0 ? [3, 1, 2] : "hello"
def t(l) = (begin; p yield; rescue => e; puts "#{l}: #{e.class}: #{e.message}"; end)
2.times do |i|
  x = pick(i)
  t("mx0") { mx0(x) }
  t("mx1") { mx1(x, 2) }
  t("lit") { [i, [i]] }
end
