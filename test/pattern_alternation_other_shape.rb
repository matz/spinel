# In an alternation, a Hash pattern does not match an Array or a scalar, nor
# an Array pattern a Hash; the first was taken as a match, and the second
# compared the Hash's size.
r = case [1, 2]
    in [0, _] | {a: 0} then false
    in {a: 1, b: 2} | [1, 2] then true
    end
p r
r = case [[1], ["2"]]
    in [[0] | nil, _] then 1
    in [[1], [1]] then 2
    in [[1], [2 | "2"]] then 3
    end
p r
p(([1, 2] in {a: 1} | [1, 2]), ({a: 1} in [1] | {a: 1}))
p(([1, 2] in {a: 1} | [9]), ([1, 2] in {a: 1} | [1, 2]), ({a: 1} in [9] | {b: 1}), ({a: 1} in [9] | {a: 1}), ({a: 1} in [_] | {b: 1}))
p((case [1, 2]; in {a: 1} then 1; in {b: 2} | [2, 2] then 2; in [1, _] | {a: 1} then 3 end))
p((case {a: 1}; in [_] | [] then 1; in [_, _] | {a: 2} then 2; in {a: 1} | [_] then 3 end))
p((5 in {a: 1} | [5]), (5 in {a: 1} | 5), ("s" in {a: 1} | [1] | String), (:s in [_] | {}), (nil in {} | []), (1.5 in {a: 1} | Float))
