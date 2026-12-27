# send(:initialize_copy, x) and send(:initialize, ...) on an Array, a Hash or
# a String fill the receiver through the builtin's own methods: a program's
# own replace, clear, fill or default= of the class does not run.
class Array
  def replace(o)
    puts "user Array#replace"
    self
  end

  def clear
    puts "user Array#clear"
    self
  end
end

class H < Hash
  def replace(o)
    puts "user H#replace"
    self
  end
end

class Hash
  def default=(v)
    puts "user Hash#default="
  end
end

class String
  def replace(o)
    puts "user String#replace"
    self
  end
end

a = [1]
a.send(:initialize_copy, [2, 3])
p a

h = H.new
h[:a] = 1
h.send(:initialize_copy, {b: 2})
p h

s = +"ab"
s.send(:initialize_copy, "cd")
p s

b = [1]
b.send(:initialize)
p b

d = [1]
d.send(:initialize, [5, 6])
p d

g = {a: 1}
g.send(:initialize, 4)
p g, g[:zz]

t = +"x"
t.send(:initialize, "yz")
p t

# a direct call still runs the program's own methods
a.replace([9])
p a
h.replace({c: 3})
p h
