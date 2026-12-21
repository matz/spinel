# Method#owner of a singleton method of a builtin class or module is that
# singleton class, and inspect names the receiver (Array.try_convert). An
# instance method of a builtin class run on a class value names the singleton
# of the receiver and its owner (#<Class:Object>(Class)#new).

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue NameError, TypeError => e
  puts "#{label}: #{e.class}"
end

show("Array try_convert owner") { Array.method(:try_convert).owner }
show("Hash try_convert owner") { Hash.method(:try_convert).owner }
show("File join owner") { File.method(:join).owner }
show("File exist? owner") { File.method(:exist?).owner }
show("Integer sqrt owner") { Integer.method(:sqrt).owner }
show("Math sqrt owner") { Math.method(:sqrt).owner }
show("Kernel format owner") { Kernel.method(:format).owner }
show("Struct new owner") { Struct.method(:new).owner }
show("String new owner") { String.method(:new).owner }
show("Time now owner") { Time.method(:now).owner }
show("Array try_convert call") { Array.method(:try_convert).call([1]) }
show("Integer sqrt call") { Integer.method(:sqrt).call(16) }
show("File join call") { File.method(:join).call("a", "b") }
show("File join inspect") { File.method(:join).inspect }
show("Math sqrt owner unbound") { Math.method(:sqrt).unbind.owner }
show("File join unbound inspect") { File.method(:join).unbind.inspect }

class Sub < Array; end
show("Sub try_convert owner") { Sub.method(:try_convert).owner }
show("Object new owner") { Object.method(:new).owner }
show("Object new inspect") { Object.method(:new).inspect }
show("Module new inspect") { Module.method(:new).inspect }
show("Class new inspect") { Class.method(:new).inspect }

class Mine
  def self.hi = 1
end
show("user class method owner") { Mine.method(:hi).owner }
show("instance method owner") { [].method(:push).owner }
show("module method owner") { 1.method(:clamp).owner }
