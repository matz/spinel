# A top-level #to_int under a condition that ran: Array#[] of any object
# calls it.
if ARGV.empty? then def to_int = 1 end
class Qux; end
p [10, 20][Qux.new]
p [10, 20, 30].fetch(Qux.new)
