# A reopening a require_relative brings takes its place at the require:
# boxed calls on both sides of it keep the builtin, as for one written out.
def t(x) = p(x.size)
x = [[1, 2].each, 2][ARGV.size]
t(x)
require_relative "reopen_boxed_enum_required/big"
p x.size > 0
