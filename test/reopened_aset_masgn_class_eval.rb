# A `[]=` that a `class_eval` block under a false `if` would make is never
# made: a multiple-assignment index target keeps the builtin store.
Hash.class_eval do
  def []=(k, v)
    store(k, v * 10)
  end
end if ARGV.size > 5
h = {}
h[:a], h[:b] = 1, 2
p h

pr = proc do
  Array.class_eval do
    def []=(i, v)
      puts "mine"
    end
  end
end
a = [0, 0]
a[0], a[1] = 1, 2
p a
