# A method's own block forwarded to select / filter / reject / to_h of a
# receiver that may be an Array or a Hash hands on as many values as were
# yielded: one an Array element, two a Hash's key and value.
def go(o, m, &b) = o.__send__(m, &b)
def wrap(o, m) = go(o, m) { |x, y| yield x, y }
go([1, "a"], :first) if ARGV.size > 99
p wrap({ a: 1, b: 2 }, :select) { |k, v| v > 1 }

def sel(o, &b) = o.select(&b)
def rej(o, &b) = o.reject(&b)
def fil(o, &) = o.filter(&)
p sel([1, 2, 3]) { |x| x.odd? }
p sel([[1, 2], [3, 4]]) { |x| x == [3, 4] }
p sel([[1, 2], [3, 4]]) { |a, b| b == 2 }
p sel([[1, 2], [3, 4]]) { |*r| r.size == 1 }
p sel({ a: 1, b: 2 }) { |k, v| v == 2 }
p sel({ a: 1, b: 2 }) { |k| k == :a }
p sel({ a: 1, b: 2 }) { |*r| r == [:b, 2] }
p rej({ a: 1, b: 2 }) { |k, v| v == 2 }
p rej([5, 6]) { |x| x == 5 }
p fil({ x: 3, y: 4 }) { |k, v| v > 3 }
p fil(%w[p q]) { |s| s == "q" }

def to(o, &b) = o.to_h(&b)
p to([[1, 2]]) { |a, b| [b, a] }
p to({ a: 1 }) { |k, v| [v, k] }
