require_relative "aryread"
lists = [["a", "b"], ["c"], []]
lists.each { |list| p AryRead.read(list) }
[[1, 2], [3]].each { |list| p AryRead.read(list) }
[[1.5, 2.5], [3.5]].each { |list| p AryRead.read(list) }
[[:a, :b], [:c]].each { |list| p AryRead.read(list) }
p AryRead.read([1, "a"])
