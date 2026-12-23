# A reopened Array#each_entry on a parameter that may also be an
# Enumerator: the reopening runs on the caller's Array.
class Array
  def each_entry
    self << "s"
  end
end
def add(list) = list.each_entry { |x| x }
xs = []
add(xs)
add([1, 2].each) if ARGV.size > 99
p xs
