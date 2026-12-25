# A global stored by a method that is only called through a Method object
# takes the type of what the method stores
def keep(x); $keep = x; $keep; end
p [[1, 2], 5][ARGV.size].map(&method(:keep))

def store(x)
  $stored = x
end
p [[3, 4], 5][ARGV.size].map(&method(:store))
p $stored
