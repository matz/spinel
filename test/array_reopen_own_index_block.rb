# A reopened Array#index of the program's own runs, also with a block:
# the call is not renamed to the library's find_index.
class Array
  def index(*a) = "own index"
end
p [1, 2].index { |x| x > 1 }
p [1, 2].index(2)
