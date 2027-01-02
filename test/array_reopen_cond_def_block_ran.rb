# A reopened Array with a def under a run-time condition that ran:
# the program's method answers, with or without a block.
class Array
  if ARGV.size == 0
    def index = :own
    def map = :own2
  end
end
p [1, 2, 3].index { _1 == 2 }
p [1, 2, 3].index
p [1, 2, 3].map { _1 * 2 }
