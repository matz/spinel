# An `||` or `&&` whose operands are conditionals each arm of which raises
# (a call no method answers) has no type of its own; beside an object in a
# ternary its value is held boxed, and the typed return, local or argument
# it lands in takes it unboxed.
class LrcGadget; end

class LrcWidget
  def initialize(value, loud)
    @value = value
    @loud = loud
  end

  def either(key, force = false)
    (force || @value.is_a?(Hash)) ? ((@loud ? @value.shout : @value[key]) || (@loud ? @value.shout : @value["*"])) : @value
  end

  def both(key, force = false)
    (force || @value.is_a?(Hash)) ? ((@loud ? @value.shout : @value[key]) && (@loud ? @value.shout : @value["*"])) : @value
  end

  def held(key, force = false)
    v = (force || @value.is_a?(Hash)) ? ((@loud ? @value.shout : @value[key]) || @value) : @value
    v
  end

  def passed(key, force = false)
    name_of((force || @value.is_a?(Hash)) ? ((@loud ? @value.shout : @value[key]) || (@loud ? @value.shout : @value["*"])) : @value)
  end

  def name_of(g) = g.class.name
end

[false, true].each do |loud|
  w = LrcWidget.new(LrcGadget.new, loud)
  p w.either("a").class
  p w.both("a").class
  p w.held("a").class
  p w.passed("a")
  %i[either both held passed].each do |m|
    begin
      w.send(m, "a", true)
      puts "#{m}: no raise"
    rescue NoMethodError => e
      puts "#{m}: #{e.message}"
    end
  end
end
