Acc.set(:title, "one")
p Acc.title
Acc.set(:title, "two")
p Acc.title, Acc.kind
Low.new(1).field(:size, 1)
Low.new(1).field(:size, 2)
p Low.new(1).size, Low.new(1).twice
