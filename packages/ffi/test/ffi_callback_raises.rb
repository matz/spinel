# An exception raised in a callback waits for the C function to finish: the
# callback answers zero, C runs on, and the call raises when it returns. It was
# raised out of the callback, over C's frames.
require "ffi"

module C
  extend FFI::Library
  ffi_lib FFI::Library::LIBC
  callback :cmp, [:pointer, :pointer], :int
  attach_function :qsort, [:pointer, :size_t, :size_t, :cmp], :void
  attach_function :bsearch, [:pointer, :pointer, :size_t, :size_t, :cmp], :pointer
end

def ints(*a) = FFI::MemoryPointer.new(:int, a.size).tap { |m| m.write_array_of_int(a) }

def t(name)
  r = yield
  puts "#{name}: returned #{r.is_a?(FFI::Pointer) ? "a pointer" : r.inspect}"
rescue Exception => e
  puts "#{name}: #{e.class} #{e.message}"
end

# C goes on calling: every element is still there, and the last exception is
# the one raised
m = ints(3, 1, 2, 0)
n = 0
t(:every) { C.qsort(m, 4, 4) { |a, b| n += 1; raise ArgumentError, "every" } }
puts n > 1
p m.read_array_of_int(4).sort

# one a later callback followed is dropped, as the gem drops it
n = 0
t(:first) { C.qsort(ints(2, 1, 3), 3, 4) { |a, b| n += 1; raise "first" if n == 1; a.read_int <=> b.read_int } }

key = ints(5)
one = ints(5)
t(:one) { C.bsearch(key, one, 1, 4) { |a, b| raise KeyError, "one" } }
t(:after) { C.bsearch(key, one, 1, 4) { |a, b| 0 } }
t(:type) { C.bsearch(key, one, 1, 4) { |a, b| "no Integer" } }
t(:exit) { C.bsearch(key, one, 1, 4) { |a, b| exit 3 } }

# a call in a callback has its own
t(:nested) do
  C.bsearch(key, one, 1, 4) do |a, b|
    begin
      C.bsearch(key, one, 1, 4) { |c, d| raise "inner" }
    rescue => e
      puts "rescued #{e.message}"
    end
    0
  end
end
t(:through) { C.bsearch(key, one, 1, 4) { |a, b| C.bsearch(key, one, 1, 4) { |c, d| raise "deep" }; 0 } }

# a throw and a return leave at once, and the next call is clean
t(:throw) { catch(:done) { C.bsearch(key, one, 1, 4) { |a, b| throw :done, 7 } } }
def leave(key, one) = [1].each { C.bsearch(key, one, 1, 4) { |a, b| return 9 } }
t(:return) { leave(key, one) }
t(:clean) { C.bsearch(key, one, 1, 4) { |a, b| 0 } }

f = FFI::Function.new(:int, [:int]) { |x| raise IndexError, "f#{x}" }
t(:function) { f.call(3) }

# each thread has its own
fs = 4.times.map { |i| FFI::Function.new(:int, [:pointer, :pointer]) { |a, b| Thread.pass; i.odd? ? raise("t#{i}") : 0 } }
r = fs.map do |fn|
  Thread.new do
    C.bsearch(key, one, 1, 4, fn).null?
  rescue => e
    e.message
  end
end
p r.map(&:value)

# many threads at once, each with a callback made beforehand
C.attach_function :getenv, [:string], :pointer
fs = 8.times.map do |i|
  calls = 0
  FFI::Function.new(:int, [:pointer, :pointer]) { |a, b| (calls += 1) % 3 == 0 ? raise("#{i}:#{calls}") : 0 }
end
r = fs.each_with_index.map do |fn, i|
  Thread.new do
    bad = 0
    1.upto(300) do |k|
      C.getenv("SPINEL_NO_SUCH_VARIABLE")
      begin
        C.bsearch(key, one, 1, 4, fn)
        bad += 1 if k % 3 == 0
      rescue => e
        bad += 1 if e.message != "#{i}:#{k}"
      end
    end
    bad
  end
end
p r.map(&:value)
p Thread.current.keys.empty?
