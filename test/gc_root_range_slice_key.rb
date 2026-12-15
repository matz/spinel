# spinel: gc-stress
# A boxed slice evaluates both keys before dispatch. The first key's
# temporary must keep both Range endpoints alive while the second allocates.
def key(i)
  "a#{i}".."z#{i}"
end

def pick(i)
  i == 1 ? { key(2) => 1, "x" * 50 => 2 } : [2, 3]
end

p pick(1).slice(key(2), "x" * 50).values
