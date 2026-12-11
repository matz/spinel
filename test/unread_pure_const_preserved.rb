# Edge cases where constant initializations must NOT be pruned (#10592):
# defined?, dynamic class-value reads, valued assignments, chained writes,
# reassignments, conditionals, side effects, raising initializers, and
# overridden #freeze.

class Array
  def freeze
    puts "array-freeze"
    self
  end
end

class Kept
  FROZEN_ARR = [1, 2, 3].freeze
  FOR_DEFINED = [4, 5]
  FOR_DYN = [6, 7]
end

def check_defined(k)
  defined?(k::FOR_DEFINED)
end

def read_dyn(k)
  k::FOR_DYN
end

puts defined?(Kept::FOR_DEFINED)
puts check_defined(Kept)
p read_dyn(Kept)

puts (VALUED_PUTS = [1, 2]).size
y = (VALUED_ASSIGN = [3, 4])
p y

CHAIN_A = CHAIN_B = [5, 6]
p CHAIN_A, CHAIN_B

REASSIGNED = 1
REASSIGNED = 2
puts REASSIGNED

flag = true
if flag
  COND_C = [7, 8]
end
p COND_C

def side_fx
  puts "side-fx"
  [9]
end
FX_C = side_fx

begin
  BAD_RANGE = 1.."a"
rescue TypeError, ArgumentError
  puts "bad-range-raised"
end

begin
  class EarlyRef
    FIRST = SECOND
    SECOND = 1
  end
rescue NameError
  puts "early-ref-raised"
end

MUT_H = { a: 1 }
UNUSED_FREEZE_H = MUT_H.freeze
p MUT_H.frozen?

MUT_S = +"abc"
UNUSED_FREEZE_S = MUT_S.freeze
p MUT_S.frozen?

CHAIN0 = 10
CHAIN1 = CHAIN0
CHAIN2 = CHAIN1
CHAIN3 = CHAIN2
puts CHAIN3
