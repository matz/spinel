# A `private :[]=` that runs after a multiple assignment, or never, does
# not stop the assignment: its index target keeps the builtin store.
class Hash
  def []=(k, v)
    store(k, v)
  end
end
h = {}
h[:a], h[:b] = 1, 2
p h
class Hash
  private :[]= if ARGV.size > 5
end
class Hash
  private :[]=
end
