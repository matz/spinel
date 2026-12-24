# Random#== given a boxed value that may hold a Random compares the state.
r = Random.new(1)
p r == { k: Random.new(1), j: 2.5 }[:k]
p r == { k: Random.new(2), j: 2.5 }[:k]
p r == { k: Random.new(1), j: 2.5 }[:j]
p Random.new(3) == [Random.new(3), "s"][0]
p Random.new(3) == [Random.new(3), "s"][1]
r.rand
p r == [Random.new(1), nil][0]
