# A class body's loop over a Hash's keys or values that defines methods by
# them: each_key, each_value, keys.each and values.each.
class Order
  STATES = { new: %i[paid cancelled], paid: %i[shipped], shipped: [], cancelled: [] }.freeze
  attr_reader :state
  def initialize = @state = :new
  STATES.each_key do |s|
    define_method("#{s}?") { @state == s }
    define_method("#{s}!") { move(s) }
  end
  private def move(to)
    raise ArgumentError, "no way from #{@state} to #{to}" unless STATES.fetch(@state).include?(to)
    @state = to
  end
end
o = Order.new
o.paid!
p o.paid?, o.new?, o.state
begin
  o.cancelled!
rescue ArgumentError => e
  puts e.message
end

class Words
  NAMES = { a: "one", b: "two", c: "two" }
  NAMES.each_value { |v| define_method("say_#{v}") { v.upcase } }
  NAMES.values.each { |v| define_method("len_#{v}") { v.size } }
  NAMES.keys.each { |k| define_method(k) { NAMES[k] } }
  { x: 1, y: 2 }.each_key { |k| define_method(k) { k } }
  # the loop's value is the Hash
  SAME = NAMES.each_key { |k| k }
end
w = Words.new
p w.say_one, w.say_two, w.len_two, w.a, w.c, w.x, w.y, Words::SAME.equal?(Words::NAMES)
