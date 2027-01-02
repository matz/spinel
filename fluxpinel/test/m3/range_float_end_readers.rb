# the readers of a Range from an Integer to a Float, infinite too
def t; p yield; rescue => e; p e.class, e.message; end
t {(1...2.5).max}
t {(1...2.5).end}
t {(1...2.5).exclude_end?}
t {(1..Float::INFINITY).end}
t {(1...Float::INFINITY).end}
t {(1...Float::INFINITY).exclude_end?}
t {(1...Float::INFINITY).max}
t {(1...Float::INFINITY).minmax}
t {(1..Float::INFINITY).last}
t {(1..Float::INFINITY).size}
t {(1..Float::INFINITY).count}
t {(1...2.5).min}
t {(1..-Float::INFINITY).exclude_end?}
t {(1..-Float::INFINITY).minmax}
t {(1...3.0).exclude_end?}
t {(1..3.0).exclude_end?}
t {(1...3.0).last}

# A Float begin keeps an Integer end past the precision of a double.
n = 9007199254740993
r = 0.5..n
t { [r.end, r.last, r.max, r.minmax, r.cover?(n), r.cover?(n..n)] }
t { [r == (0.5..(n - 1)), (0.5..(n - 1)).eql?(0.5..9007199254740992.0)] }
t { (n + 1).clamp(r) }
t { (n + 1).clamp(0.5...n) }
