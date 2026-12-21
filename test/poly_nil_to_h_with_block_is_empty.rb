# to_h with a block on a value that may be nil: nil.to_h runs no block and
# answers {}
x = nil
x = [1] if ARGV.size > 9
p x.to_h { |a| [a, a] }, x.to_h { |a, b| 5 }
