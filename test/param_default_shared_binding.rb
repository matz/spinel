# spinel: gc-stress
# A default closure and the body must see each other's writes.
def share(n = 0, inc = -> { n += 1 }, read = -> { n })
  inc.call
  p n
  n += 1
  p read.call
end
share
share(3)

# A later default can call an earlier one before the body runs.
def keywords(x:, change: -> { x += 1 }, after: change.call)
  change.call
  p [x, after]
end
keywords(x: 5)
keywords(x: 5, change: -> { 3 })

# Both closures keep the binding alive after the method returns.
def pair(n, reader = -> { -> { n } })
  n = 9
  [reader.call, -> { n = 7 }]
end
read, write = pair(3)
p read.call
write.call
p read.call
