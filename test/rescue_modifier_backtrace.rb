# The exception a rescue modifier catches carries the backtrace a begin/rescue
# gives it: an Array, the raise point's frame in a release build.
def d1
  raise "x"
end

z = (d1 rescue $!)
p z.backtrace.class
p z.backtrace.first == (begin; d1; rescue => e; e; end).backtrace.first

d1 rescue p($!.backtrace.class)
d1 rescue p($!.backtrace.first.end_with?("in 'Object#d1'"))
