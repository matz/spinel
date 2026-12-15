# Nested value-position index operator writes keep outer and inner hoisted temps isolated
$log = []
def pick(tag, obj)
  $log << tag
  obj
end

a = [10, 20, 30]
b = [0, 1]
r = (pick(:a, a)[pick(:b, b)[pick(:i, 0)] += 1] += 5)
p [r, a, b, $log]

h = { a: 1, b: 2 }
k = [:a, :b]
r2 = (pick(:h, h)[pick(:k, k)[pick(:j, 0)] = :b] += 10)
p [r2, h, k, $log]
