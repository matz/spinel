# A define_singleton_method for Thread.fork or Thread.start under an `if`
# that does not run leaves the builtin in place: both calls still make a
# thread.
if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
  Thread.define_singleton_method(:fork) { |*a, &b| b.call }
end
p Thread.fork { 5 }.value
class Thread
  define_singleton_method(:start) { |*a| :never } if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
end
t = Thread.start { 6 }
p t.class
p t.value
