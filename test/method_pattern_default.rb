# The defaults run before destructuring. A closure sees the same locals
# after destructuring, and a supplied argument skips its default.
def inspect_pair((x, y), before: x, later: -> { x })
  [before, x, y, later.call]
end
p inspect_pair([1, 2])
p inspect_pair([3, 4], before: false)
p inspect_pair([5, 6], before: nil)

def nested_pair((a, (b, *c)), snapshot = [a, b, c], key: b)
  [snapshot, key, a, b, c]
end
p nested_pair([1, [2, 3, 4]])

def ordered_pair((x, y), seed: (x = 3), before: x)
  [seed, before, x, y]
end
p ordered_pair([7, 8])

def pair((x, y), before: x)
  [before, x, y]
end
p pair([1, 2])
p method(:pair).call([1, 2])
p method(:pair).to_proc.call([1, 2])
p method(:pair).to_proc.call([1, 2], before: 9)
