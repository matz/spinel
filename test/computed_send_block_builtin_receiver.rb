# A send whose name the run computes, given a block, on a receiver typed as a
# builtin class: the block goes to the method the name selects, whatever that
# method hands it (each arm's block is typed apart).
n = "map".dup
p [1, 2, 3].send(n) { |x| x * 2 }
r = []
[1, 2].send("each".dup) { |x| r << x }
p r
f = ->(x) { x + 10 }
p [1, 2, 3].send(n, &f)
p ["a", "b"].send(n) { |x| x.upcase }
p({x: 1}.send("each_with_object".dup, []) { |(k, v), acc| acc << k })
