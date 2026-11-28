# A method that hands its block on from two sites (`def f(&) = g(&) + g(&)`)
# reaches its callers' blocks once per path: through a chain of such
# methods the walk to a yield's blocks went down every path, 2^k of them
# for k levels, listing the same blocks again each time. Each method is
# walked once now; the blocks every path reaches still answer: a nil one,
# a builtin call on a yield's value and blocks of two types.

def leaf = yield(-3)
def mid(&) = [leaf(&), leaf(&)]
def top(&) = mid(&) + mid(&)
p top { |v| v }
p top { |v| v > 0 ? v : nil }

def abs_leaf = yield(-2).abs
def abs_mid(&) = abs_leaf(&) + abs_leaf(&)
def abs_top(&) = abs_mid(&) * abs_mid(&)
p abs_top { |v| v * 3 }
p abs_top { |v| v - 1 }

def nil_leaf = (x = yield; x.nil? ? 0 : x + 1)
def nil_left(&) = nil_leaf(&)
def nil_right(&) = nil_leaf(&)
def nil_top(&) = [nil_left(&), nil_right(&)]
p nil_top { 1 }
p nil_top { nil }

def str_leaf = yield.to_s
def str_left(&) = str_leaf(&)
def str_right(&) = str_leaf(&)
def str_top(&) = str_left(&) + str_right(&)
p str_top { 7 }
p str_top { "s" }
