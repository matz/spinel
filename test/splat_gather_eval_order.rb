# Splat argument gathering must evaluate arguments strictly left to right
# without hoisting a later argument's prelude ahead of earlier reads or calls.
k = 5
p [].push(k, *(k = 7; [1]))

k = 5
p [].push(*(k = 7; [1]), k)

log = []
def h(log)
  log << 1
  :a
end
p [].push(h(log), *(log << 2; [:b]))
p log

a = [10]
p a.push(*(a = [20]; [1]))
p a

a = [10, 20]
i = 0
p a.insert(i, *(i = 1; [99]))

a = [1]
p a.insert((a << 9; 0), *([7]))

k = 5
p [1].unshift(k, *(k = 7; [2]))
