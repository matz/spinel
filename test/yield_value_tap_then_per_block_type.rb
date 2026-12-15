# The value of yield (or of a block's call) as the receiver of tap or then
# answers each call's block value, where the blocks answer different types.
def s = yield.tap { }
p s { 1 }
p s { 1.5 }
p s { "a" }
def t = yield.then { |v| v }
p t { 1 }
p t { 1.5 }
p t { :x }
def u = yield.tap { |v| p v }
p u { 2 }
p u { [1] }
def w = yield.sum.tap { }
p w { [1, 2] }
p w { [1.5] }
def bc(&b) = b.call.tap { }
p bc { 1 }
p bc { 1.5 }
def n = yield.tap { }
p n { nil }
p n { 3 }
def o(x) = yield(x).tap { |v| v }
p o(1) { |a| a ? a + 1 : nil }
p o(nil) { |a| a ? a + 1 : nil }
p o(2) { |a| a.to_s }
