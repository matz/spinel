# A builtin singleton method that a subclass of a builtin class inherits
# (A.try_convert for class A < Array, B.exist? for class B < File) is the
# builtin's, through bind as well as a direct call. A class method that the
# subclass defines itself wins. Kernel.send is an instance method of Kernel,
# so its owner is Kernel.

def show(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue NameError, TypeError => e
  puts "#{label}: #{e.class}"
end

class A < Array; end
class B < File; end
class C < Array
  def self.try_convert(_) = :mine
end
class H < Hash; end
class I < IO; end

show("A.try_convert") { A.try_convert([1]) }
show("A.method owner") { A.method(:try_convert).owner }
show("bind call") { Array.method(:try_convert).unbind.bind(A).call([1]) }
show("bind_call") { Array.method(:try_convert).unbind.bind_call(A, [1]) }
show("bind owner") { Array.method(:try_convert).unbind.owner }
show("bind on Array") { Array.method(:try_convert).unbind.bind(Array).call([2]) }
show("user override") { C.try_convert([1]) }
show("B.exist?") { B.exist?("/") }
show("B.join") { B.join("a", "b") }
show("B.method call") { B.method(:exist?).call("/") }
show("H.try_convert") { H.try_convert({ a: 1 }) }
show("I.try_convert") { I.try_convert(STDOUT) }
show("A.new class") { A.new.class }
show("A[] class") { A[1, 2].class }
show("Kernel.send owner") { Kernel.method(:send).owner }
show("Kernel.send inspect") { Kernel.method(:send).inspect }
show("Kernel.send call") { Kernel.send(:format, "%d", 3) }
show("Object.method(:send) owner") { Object.method(:send).owner }
