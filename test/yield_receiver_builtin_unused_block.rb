# A block a builtin leaves unused does not change what a call on a yield
# answers at each site.
def same_kind = yield.clamp(0..5) { }
p same_kind { 3 }
p same_kind { 3.0 }
def ab = yield.abs { |x| x }
p ab { -3 }
p ab { -3.5 }
def fr = yield.reverse { 1 }.first { 2 }
p fr { [1, 2] }
p fr { ["a", "b"] }
def pl = yield.succ { }.to_s { }
p pl { 3 }
p pl { "a" }
def nx = yield.first
p nx { [1] }
p nx { ["x"] }
def cl(&b) = yield.clamp(1, 5, &b)
p cl { 9 }
p cl { 0.5 }
def tp = yield.dup { }
p tp { [1] }
p tp { "s" }
p tp { 2.5 }
