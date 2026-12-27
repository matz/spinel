# a send of a run-time name may spell a helper the compiler makes: the call
# that made the helper still runs it
a = [3, 1, 2]
p a.count { |x| x > 1 }
%w[__enum_count__0].each { |n| p((send("#{n}", a) rescue $!.class)) }
# ...and a send that spells the helper's name finds no method
p((send("__enum_count__0", a) rescue $!.class))
module Enumerable
  def count = 42
end
p a.count, (1..3).count
