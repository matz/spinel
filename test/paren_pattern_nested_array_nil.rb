case [1, [2, 3]]
in [Integer => a, ([Integer => b, *])] then p [a, b]
end
case {a: [1, 2, 3]}
in {a: ([1, *rest])} then p rest
end
