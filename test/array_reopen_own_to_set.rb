# A reopened Array#to_set of the program's own runs: the call is not
# lowered to Set.new.
class Array
  def to_set = "own to_set"
end
p [1, 2].to_set
p [3].to_set.size
