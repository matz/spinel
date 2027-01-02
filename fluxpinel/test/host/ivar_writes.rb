# The writes of the ivars of an object of the kernel (test/kernel/app.rb)
# from a script. A value that fits the C type of the field goes to the
# field, and the compiled code reads it. So does an Integer for a Float,
# as a Float. Another value raises TypeError, so the file has its own
# expected output. Only make test-host runs this file.

def try(what)
  yield
  puts "#{what}: written"
rescue TypeError, NotImplementedError => e
  puts "#{what}: #{e.class}: #{e.message}"
rescue FrozenError => e
  puts "#{what}: #{e.class}"
end

c = FxKernel.cell("box", 4)
puts FxKernel.cell_line(c)

# each kind with a write, read back by the script and by the compiled code
c.instance_variable_set(:@name, "crate")
c.instance_variable_set(:@label, "bin")
c.instance_variable_set(:@w, 10)
c.instance_variable_set(:@ratio, 2.5)
c.instance_variable_set(:@kind, :round)
c.instance_eval { @open = true }
c.instance_variable_set(:@owner, FxKernel.make("other"))
p c.instance_variable_get(:@name), c.instance_variable_get(:@label), c.instance_variable_get(:@w)
p c.instance_variable_get(:@ratio), c.instance_variable_get(:@kind), c.instance_variable_get(:@open)
puts FxKernel.cell_line(c)

# a value of another class
try("a String field and an Integer") { c.instance_variable_set(:@label, 3) }
try("a String field and a Symbol") { c.instance_variable_set(:@label, :crate) }
try("a String field and nil") { c.instance_variable_set(:@label, nil) }
try("a Float field and an Integer") { c.instance_variable_set(:@ratio, 2) }
try("a Symbol field and a String") { c.instance_variable_set(:@kind, "round") }
try("a Boolean field and nil") { c.instance_variable_set(:@open, nil) }
try("an object field and a String") { c.instance_variable_set(:@owner, "x") }
try("an object field and nil") { c.instance_variable_set(:@owner, nil) }
try("an object field and an object of another class") { c.instance_variable_set(:@owner, c) }
puts FxKernel.cell_line(c)

# a field of any value takes each value
try("a field of any value and an Integer") { c.instance_variable_set(:@name, 3) }
try("a field of any value and nil") { c.instance_variable_set(:@name, nil) }
p c.instance_variable_get(:@name)
c.instance_variable_set(:@name, "crate")

# an Array and a Hash
try("an Array field") { c.instance_variable_set(:@tags, ["c"]) }
try("a Hash field") { c.instance_variable_set(:@sizes, { "w" => 2 }) }

# an ivar that the object has not set, in a class that keeps the order of
# the first writes, and then after the compiled code sets it
try("an ivar that is not set") { c.instance_variable_set(:@late, :early) }
FxKernel.cell_grow(c)
try("the ivar after the compiled code set it") { c.instance_variable_set(:@late, :again) }
p c.instance_variable_get(:@late), c.instance_variables

# a frozen object
c.freeze
try("a frozen object") { c.instance_variable_set(:@w, 1) }
puts FxKernel.cell_line(c)
