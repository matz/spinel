# spinel: share
# spinel: gc-stress

def check(label, value)
  puts "#{label}: #{value.inspect}"
end

hi = {}
i = 0
while i < 2000
  hi[i * 65536] = i
  i += 1
end
sum = 0
i = 0
while i < 2000
  sum += hi[i * 65536]
  i += 1
end
check("stride sum", sum)
check("stride key?", hi.key?(123 * 65536))
check("stride miss", hi[123 * 65536 + 1])
i = 0
while i < 2000
  hi.delete(i * 65536) if i % 2 == 0
  i += 1
end
check("stride size after delete", hi.size)
check("stride deleted", hi[0])
check("stride kept", hi[65536])
hi[0] = 99
check("stride reinsert", hi[0])

hs = {}
i = 0
while i < 500
  hs[i * 131072] = "v" + i.to_s
  i += 1
end
check("intstr lookup", hs[499 * 131072])
check("intstr fetch", hs.fetch(7 * 131072))
check("intstr miss", hs[7 * 131072 + 5])
hs.delete(7 * 131072)
check("intstr deleted", hs[7 * 131072])
check("intstr size", hs.size)
