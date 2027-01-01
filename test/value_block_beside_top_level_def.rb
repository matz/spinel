# A block beside the value to count, or a pattern, is unused also where the program has a private top-level def of the name.
def count(x) = "top #{x}"
def any?(x) = "top #{x}"

def cnt(o, *a, &b) = o.count(*a, &b)
def val(o, x, &b) = o.count(x, &b)
def has(o, x) = o.any?(x) { false }

p cnt([1, 2]) { |x| x > 1 }, cnt("abca", "a"), cnt([1, 1], 1)
p val([1, 2, 1], 1) { 3 }, val("abca", "a"), val({ a: 1 }, [:a, 1])
p has([1, "a"], String), has([1], String)
p self.count(1), count(2) { 5 }
