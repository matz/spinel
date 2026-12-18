# super from a reopened == of a value class reaches Object's identity test
# (Symbol, true), and from a reopened frozen? answers true for them, and for
# a Range unless it is a dup. Where nothing sits above a reopened method
# (Time#+, Array#[]) the super raises NoMethodError.

class Symbol; def ==(o) = (puts "seq"; super); end
class TrueClass; def ==(o) = (puts "teq"; super); end
class Range; def frozen? = super; end
class Float; def frozen? = super; end
class Symbol; def frozen? = super; end
class Time; def +(n) = super(n * 2); end

sy, t = [:a, true]
p sy == sy, :a == :b
p t == t, true == 1

p (1..2).frozen?, 1.5.frozen?, :a.frozen?
p (1..2).dup.frozen?, Range.new(1, 2).frozen?, (1..2).dup.freeze.frozen?

begin
  Time.at(0) + 5
rescue NoMethodError => e
  puts e.message
end
class Array; def [](i) = super; end
begin
  [1, 2][0]
rescue NoMethodError => e
  puts e.message
end

class Symbol; def eql?(o) = ($never ? super : true); end
p :a.eql?(:b)
