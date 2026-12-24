# A constant whose value is nil keeps it in a parameter with an Integer
# default, read directly or through a local.
def keep_it(a = 3) = a.inspect
def none = nil
def same(v) = v

module Held
  INNER = [nil, 1].first
end

FIRST = [nil, 1].first
FROM_CALL = none
FROM_ARG = same(nil)
FROM_IF = (1 if ARGV.size > 5)
NUMS = [1, 2]
PAST_END = NUMS[9]
TABLE = { a: 1 }
ABSENT = TABLE[:b]

p keep_it(FIRST), keep_it(FROM_CALL), keep_it(FROM_ARG)
p keep_it(FROM_IF), keep_it(PAST_END), keep_it(ABSENT)
a = FIRST
b = FROM_CALL
c = FROM_ARG
p keep_it(a), keep_it(b), keep_it(c)
p keep_it, keep_it(7)
p FIRST || 5, FROM_CALL.nil?
p keep_it(Held::INNER)
