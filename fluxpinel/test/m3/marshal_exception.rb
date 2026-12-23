# Marshal.dump and Marshal.load of an exception
def copy(e) = Marshal.load(Marshal.dump(e))

def caught
  yield
rescue Exception => e
  e
end

def refused(e)
  Marshal.dump(e)
  puts "dumped"
rescue TypeError => err
  puts err.message.sub(/0x\h+/, "0x")
end

class Failure < StandardError
  attr_reader :code

  def initialize(code)
    @code = code
    super("code #{code}")
  end
end

class OwnText < StandardError
  def message = "own"
end

p Marshal.dump(RuntimeError.new("x")), Marshal.dump(RuntimeError.new)
p copy(RuntimeError.new("x")), copy(RuntimeError.new).message, copy(RuntimeError.new).backtrace
p copy(OwnText.new("q")).message, copy(RuntimeError.new("a\0b")).message

# the backtrace
e = caught { raise ArgumentError, "bad" }
p copy(e).class, copy(e).backtrace == e.backtrace, copy(e).backtrace_locations
e.set_backtrace(["a:1", "b:2"])
p copy(e).backtrace

# the ivars, and no initialize
f = copy(Failure.new(5))
p f, f.code, f.instance_variables
e = RuntimeError.new("loop")
e.instance_variable_set(:@list, [1, e])
c = copy(e)
p c.instance_variable_get(:@list)[1].equal?(c)
a = copy([e, e, 1])
p a[0].equal?(a[1]), a[2]
p caught { raise copy(Failure.new(1)) }.code

# the fields of the builtin classes
e = copy(caught { missing_name })
p e.class, e.message, e.name, caught { e.receiver }.class
e = copy(caught { 5.missing(1, :b) })
p e.class, e.message, e.name, e.args, e.private_call?
e = copy(caught { { a: 1 }.fetch(:b) })
p e.message, e.key, e.receiver
p caught { copy(KeyError.new("k")).key }.class
p copy(caught { [3].each.tap(&:next).next }).result
e = copy(caught { exit 3 })
p e.message, e.status, e.success?
p copy(Interrupt.new("i")).signo, copy(Errno::ENOENT.new("f")).message, copy(Errno::ENOENT.new("f")).errno
p Marshal.dump(Errno::ENOENT.new("f"))
e = copy(caught { begin; raise "inner"; rescue; raise "outer"; end })
p e.message, e.cause

# what CRuby does not dump
refused(Class.new(StandardError).new("x"))
e = RuntimeError.new("x")
e.instance_variable_set(:@a, Class.new.new)
refused(e)
[proc {}, binding].each do |v|
  e = RuntimeError.new("x")
  e.instance_variable_set(:@a, v)
  p caught { Marshal.dump(e) }.class
end
e = RuntimeError.new("x")
def e.own = 1
refused(e)
o = Object.new
def o.own = 1
refused(o)
