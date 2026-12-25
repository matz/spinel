# A define_singleton_method for Thread.fork or Thread.start under an `if`,
# in a block that does not run, or in an eval block on another class, leaves
# the builtin in place: the calls still make a thread.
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
[].each { Thread.define_singleton_method(:start) { |*a| :never } }
p Thread.start { 7 }.value
if ENV["SPINEL_TEST_NO_SUCH_VARIABLE"]
  class Thread; define_singleton_method(:start) { |*a| :never }; end
end
p Thread.start { 8 }.value
class Other; end
Thread.singleton_class.class_eval { Other.class_eval { def start = :other } }
p Other.new.start
p Thread.start { 9 }.value
