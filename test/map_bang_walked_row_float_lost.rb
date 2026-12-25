q = [[1,2],[3,4]]
i = 0
while i < 2
  q[i].map! { |x| x > 2 ? x + 0.5 : x }
  i += 1
end
p q
r = [[1,2],[3,4]]
r.each { |row| row.map! { |x| x > 2 ? x + 0.5 : x } }
p r
w = [[1,2],[3,4]]
w.each { |row| row.map! { |x| next x + 0.5 unless x < 3; x } }
p w
n = [1,2,3]
n.map!.with_index { |x, i| i == 0 ? 2.5 : x }
p n
