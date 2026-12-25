# A reopening required ahead of its boxed calls runs.
require_relative "reopen_boxed_enum_required/big"
def t(x) = p(x.size)
x = [[1, 2].each, 2][ARGV.size]
t(x)
p x.size
