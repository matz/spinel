# The row that find answers from a lazy chain, taken apart by a multiple assignment where it stands.
a, b = [1, 2, 3].lazy.map { |x| [x, x * 2] }.find { |_, d| d > 2 }
p a, b

rules = { num: /\A\d+/, word: /\A[a-z]+/ }
kind, md = rules.lazy.map { |k, re| [k, re.match("abc 1")] }.find { |_, m| m }
p kind, md[0]

n, sq = (1..).lazy.map { |x| [x, x * x] }.detect { |_, s| s > 50 }
p n, sq

none, rest = [1, 2].lazy.map { |x| [x, x] }.find { |x, _| x > 9 }
p none, rest

(x, y), z = [[1, [2]]].lazy.map { |l, r| [l, r] }.find { |l, _| l == 1 }, 3
p x, y, z

seen = []
first, *more = [1, 2, 3, 4].lazy.map { |v| seen << v; [v, "a", "b"] }.find { |v, *| v.even? }
p first, more, seen
