# yield.to_s where the block leaves by next with a value of another kind than
# a String: the value's to_s, and the C builds.
def label
  yield.to_s
end
p label { 1 }
p label { next 2 }
p label { next "s" }
p label { next :sym }
p label { next }
p label { next 1.5 }
def l3 = yield(3).to_s
p l3 { |x| next x * 2 }
p label { next [1] }
p label { next 2**70 }
def via(&b) = b.call.to_s
p via { next 7 }
