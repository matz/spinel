# Regression for #13405:
# 1. Numeric#truncate (`to_f.truncate(ndigits)`) and polymorphic calls whose
#    receiver cannot hold a module class value must not ask for or bind into
#    a module's singleton method (`ViewHelpers.truncate`).
# 2. When a polymorphic call genuinely can reach a versioned RBS-seeded
#    singleton method through its synthetic entry wrapper (`cand_bound`), a
#    mismatched argument raises TypeError at run time rather than refusing the
#    build at synthetic line 0.

class MyNum < Numeric
  def to_f = 1.5
end

class Holder
  def self.set(a) = @a = a
  def self.get = @a
  def self.run_truncate(n) = get.truncate(n)
end

Holder.set(rand < 2 ? MyNum.new : Object.new)
p Holder.run_truncate(0)

if rand < 2
  module ViewHelpers
    #: (String, ?length: Integer) -> String
    def self.truncate(s, length: 30)
      s[0, length]
    end
  end
end

p ViewHelpers.truncate("abcdef", length: 3)

class Counter
  def fmt(n) = n * 10
end

def call_fmt(x, v)
  x.fmt(v)
end

p call_fmt(Counter.new, 4)

if rand < 2
  module Formatter
    #: (String, ?prefix: String) -> String
    def self.fmt(s, prefix: ">")
      prefix + s
    end
  end
end

p Formatter.fmt("ok")
begin
  p call_fmt(Formatter, 4)
rescue TypeError => e
  puts "TypeError: #{e.class}"
end
