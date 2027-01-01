a = (+"abc").force_encoding("US-ASCII")
empty = (+"").force_encoding("US-ASCII")
high = (+"\xff").force_encoding("US-ASCII")
p [a].join.encoding.name
p [a, "def"].join.encoding.name
p ["def", a].join.encoding.name
p [empty, "def"].join.encoding.name
p ["", a].join.encoding.name
p [empty].join.encoding.name
p [a, "é"].join.encoding.name
p [a, "é", a].join.encoding.name
p [a, a].join("x".b).encoding.name
p [a, a].join("\xff".b).encoding.name
p ["a", "b"].join(high).encoding.name
p [high, "b"].join.encoding.name
p [a, 1].join.encoding.name
p [1, "a"].join.encoding.name
p [nil, a].join.encoding.name
p [empty, 1].join.encoding.name
p [a, [a], "b"].join.encoding.name
p [a, 1].join("é").encoding.name
p [a, 1].join("\xff".b).encoding.name
# a nested Array's join has the separator's encoding
[[high, [1, 2]], [[1, 2], [3, 4]], [[1, 2], "z"], [high, [1.5, 2.5]], [high, []]].each do |nested|
  joined = nested.join(high)
  p joined.encoding.name, joined.bytes
end
p [[1, 2], "é"].join("-").encoding.name
p [[1, 2], [3]].join("\xff".b).encoding.name
# and a join's result can be joined again
p [high, [1, 2].join(high)].join.encoding.name
p [high, [1.5, 2.5].join(high)].join.encoding.name
p ["\xff".b, [1, 2].join("\xff".b)].join.encoding.name
# a piece of a String joins it again
p [high, high[0], high + high].join.bytes
p [[high, 1], high[0]].join.bytes
