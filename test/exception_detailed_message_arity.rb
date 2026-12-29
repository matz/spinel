# Subclasses defining detailed_message or full_message with positional
# arguments are reached through a plain rescue and through polymorphic arrays,
# while other exceptions raise ArgumentError on positional arguments (with or
# without keywords) and accept highlight: keywords.
class MyErr < StandardError
  def detailed_message(a, highlight: false) = "d:#{a}:#{highlight}"
  def full_message(a, b = 9, order: :top) = "f:#{a}:#{b}:#{order}"
end

class TwoArgErr < StandardError
  def detailed_message(a, b) = "d2:#{a},#{b}"
  def full_message(a, b) = "f2:#{a},#{b}"
end

class MsgArgErr < StandardError
  def message(a) = "m:#{a}"
  def backtrace(a) = ["bt:#{a}"]
end

p(begin; raise MyErr; rescue => e; e.detailed_message(1); end)
p(begin; raise MyErr; rescue => e; e.detailed_message(1, highlight: true); end)
p(begin; raise MyErr; rescue => e; e.full_message(1); end)
p(begin; raise MyErr; rescue => e; e.full_message(1, 2, order: :bottom); end)
p(begin; raise MyErr; rescue MyErr => e; e.detailed_message(1); end)
p(begin; raise MyErr; rescue MyErr => e; e.full_message(1); end)
p(begin; raise TwoArgErr; rescue => e; e.detailed_message(1, 2); end)
p(begin; raise TwoArgErr; rescue => e; e.full_message(1, 2); end)
p(begin; raise "boom"; rescue => e; begin; e.detailed_message(1); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise "boom"; rescue => e; begin; e.detailed_message(1, highlight: false); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise "boom"; rescue => e; begin; e.full_message(1); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise "boom"; rescue => e; begin; e.full_message(1, 2, order: :bottom); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise "boom"; rescue => e; e.detailed_message(highlight: false); end)
p(begin; raise "boom"; rescue => e; begin; e.message(1); rescue => ex; [ex.class.name, ex.message]; end; end)
p(begin; raise "boom"; rescue => e; begin; e.backtrace(1); rescue => ex; [ex.class.name, ex.message]; end; end)

[MyErr.new("a"), StandardError.new("b"), 42].each do |x|
  r1 = begin; x.detailed_message(1); rescue => ex; [ex.class.name, ex.message.start_with?("undefined method") ? :nomethod : ex.message]; end
  r2 = begin; x.detailed_message(1, highlight: false); rescue => ex; [ex.class.name, ex.message.start_with?("undefined method") ? :nomethod : ex.message]; end
  p [x.class.name, r1, r2]
end
