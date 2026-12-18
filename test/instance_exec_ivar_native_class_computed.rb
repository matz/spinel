require "stringio"

def run_ie(obj, fn)
  obj.instance_exec(&fn)
end

class Holder
  def initialize
    @x = 0
  end
end

def show(o)
  p o.instance_variable_get(:@x)
  p o.instance_variable_defined?(:@x)
  p o.instance_variables
  p o.remove_instance_variable(:@x)
  p o.instance_variable_defined?(:@x)
  p o.instance_variable_get(:@x)
  p o.instance_variables
end

fns = [-> { @x = 7 }, -> { @x }, -> { @x += 1 }]
sio = StringIO.new
objs = [sio, Holder.new]
names = ["@y", "@z"]
ot = Holder.new
ot.instance_variable_set(names[ARGV.size], 5)
p ot.instance_variables
i = ARGV.size
p run_ie(objs[i], fns[1])
p run_ie(objs[i], fns[0])
p run_ie(objs[i], fns[1])
p run_ie(objs[i], fns[2])
p sio.instance_variable_get(:@x)
p sio.instance_variable_defined?(:@x)
p StringIO.new.instance_variables
puts sio.inspect.sub(/0x\h+/, "0xX")
puts [sio].inspect.sub(/0x\h+/, "0xX")
puts sio.to_s.sub(/0x\h+/, "0xX")
puts format("%p", sio).sub(/0x\h+/, "0xX")
show(objs[i])
p run_ie(objs[i], fns[1])
puts sio.inspect.sub(/0x\h+/, "0xX")
sio.write("ab")
p sio.string
