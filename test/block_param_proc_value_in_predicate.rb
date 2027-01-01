# a method that reads its block parameter and hands it on, where the block is a Proc
def count_with(a, &b) = [b.nil?, a.count(&b)]
def any_with(a, &b) = [b.nil?, a.any?(&b), a.all?(&b), a.none?(&b)]
def part_with(a, &b) = [b.nil?, a.partition(&b)]
def call_in(a, &b) = [b.nil?, a.count { |x| b.call(x) }]

p count_with([1, 2], &->(x) { [x] })
p count_with([1, 2], &->(x) { x > 1 })
p count_with([1, 2], &->(x) { "s" })
p count_with([1, 2], &->(x) { nil })
p count_with({ a: 1, b: 2 }, &->((k, v)) { v })
p any_with([1, 2], &->(x) { [x] })
p any_with([1, 2], &->(x) { false })
p part_with([1, 2, 3], &->(x) { x.odd? })
p call_in([1, 2], &->(x) { [x] })

# the pairs of a Hash's each_with_index beside a yield of another kind
def pairs(h, &b) = [h.each_with_index.map(&b), (yield 1, 2)]
def pairs_yield(h) = [h.each_with_index.map { |x, i| yield x, i }, (yield "s", 2)]
def first_only(h) = [h.each_with_index.map { |x, i| yield x }, (yield 1)]

p pairs({ a: 1 }) { |x, y| [x, y] }
p pairs_yield({ a: 1, b: 2.5 }) { |x, y| [x, y] }
p first_only({ "k" => 1 }) { |x| x }
