require_relative "hash_queries"

h = HashQueries
mixed = { "a" => 1, b: 2.5, 3 => [4], nil => "n" }
p h.pairs(mixed), h.pairs({ "x" => 1, "y" => 2 }), h.pairs({ a: 1, b: nil, c: 3 }), h.pairs({})
p h.size_of(mixed), h.size_of({ 1 => 2 }), h.size_of({})
p h.sizes(mixed), h.sizes({ 1 => nil }), h.sizes({})
fallback = Hash.new("default")
fallback[:there] = false
p h.lookup(fallback, :there), h.lookup(fallback, :gone)
p h.lookup2(fallback, :gone, 7), h.lookup2({ "k" => nil }, "k", 7), h.lookup2({ "k" => 1 }, "j", 7)
p h.built
