# A subclass of a builtin with a name set by a computed instance_variable_set,
# read from a variable that holds other kinds too: an accessor never written is
# no instance variable, and the names keep the order they were set in.
class List < Array
  attr_accessor :title, :sub
end
class Text < String
  attr_accessor :title, :sub
end
class Table < Hash
  attr_accessor :title, :sub
end
name = ["@x"].first

r = List.new([1])
r.instance_variable_set(name, 2)
r.title = 3
p r.instance_variables
back = Marshal.load(Marshal.dump(r))
p back.instance_variables, back.title, back.sub, back
r = [r, r]
p Marshal.dump(r)
back = Marshal.load(Marshal.dump(r))
p back[0].instance_variables, back[1].title, back[0].equal?(back[1])

s = Text.new("a")
s.title = 3
s.instance_variable_set(name, 2)
p s.instance_variables
s = [s, 1]
p Marshal.dump(s)
p Marshal.load(Marshal.dump(s))[0].instance_variables

t = Table.new
t[:k] = 1
t.instance_variable_set(name, 2)
p t.instance_variables
t.sub = 4
p t.instance_variables
t = [t]
p Marshal.dump(t)
p Marshal.load(Marshal.dump(t))[0].instance_variables

# the variable holds the object alone
direct = List.new([7])
direct.instance_variable_set(name, 1)
direct.title = 2
copy = Marshal.load(Marshal.dump(direct))
p copy.instance_variables, copy.instance_variable_get(:@x), copy.title, copy.sub
