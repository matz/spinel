# A boxed receiver's multiple-assignment target calls a reopened []= only
# when every reopened Array and Hash []= is defined before the target.
class Array
  def []=(i, v)
    puts "arr"
    super
  end
end
h = {}
w = [h, [1]][ARGV.size]
w[:a], x = 1, 2
p h, x
class Hash
  def []=(k, v)
    puts "late"
    store(k, v)
  end
end
w[:b], x = 3, 4
p h, x
