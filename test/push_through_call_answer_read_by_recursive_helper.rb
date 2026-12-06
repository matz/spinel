def id(v) = yield(v)
def pass_on(v) = v
def show(v) = v.is_a?(Array) ? v.map { |x| show(x) } : v

groups = []
id(groups) { |v| v } << [1]
p show(groups)

nums = []
id(nums) { |v| v } << 1
p show(nums)

plain = []
pass_on(plain) << 2
p show(plain)

direct = []
direct << [3]
p show(direct)
