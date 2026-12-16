# A method spliced per block site also runs as one body through a real
# proc (a forwarded &b, a Method's call, a dispatcher made for a def that
# may run later). That body's yield answers whatever its proc's block
# answers, not the first literal block's type.

def show
  yield.inspect
end

puts show { 1 }
def relay(n, &b) = n > 0 ? relay(n - 1, &b) : show(&b)
puts relay(2) { :a }
puts relay(3) { 2.5 }
m = method(:relay)
puts m.call(1) { "s" }

def guarded
  yield.inspect
rescue => e
  "rescued #{e.class}"
end

puts guarded { 1 }
puts guarded { if ARGV.size == 99 then def guarded() = "later" end; :b }
puts guarded { 1.5 }
puts guarded { raise ArgumentError }
puts guarded { Rational(:a, 1, exception: false) }

def tail_rescue
  yield.to_s
rescue => e
end
def pass_on(n, &b) = n > 0 ? pass_on(n - 1, &b) : tail_rescue(&b)
puts pass_on(1) { :c }
puts pass_on(2) { 3.25 }

def first_block
  yield.inspect
rescue => e
end
puts first_block { Rational(1, 1..2) }
puts first_block { case ARGV.size when 99 then def first_block() = Struct.new(:a).new(1) end; Rational(2.5, :a) }
puts first_block { Rational(:a, 1, exception: false) }

# A layer's block that calls the caller's block, spliced into a String
# interpolation where another site's block answers a Float.
module DoubleLayer
  def m(a, &blk) = "L " + super(a * 10) { |x| blk.call(x) + 100 }
end
class DoubleVoice
  def m(a) = "k#{a},#{yield(1)}"
end
def call_voice(k) = k.m(1) { |x| x + 1 }
voice = DoubleVoice.new
p call_voice(voice)
class DoubleVoice; prepend DoubleLayer; end
p call_voice(voice)
p voice.m(4) { |x| x * 2.5 }
