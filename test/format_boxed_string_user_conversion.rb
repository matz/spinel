# A format String held in a value that may be something else converts an object
# of the program through its to_f, to_i or to_int, as a String literal does.
# (No other format and no fdiv here: one alone makes the program convert.)
class Real
  def to_f = 2.5
end
class Whole
  def to_i = 7
end
class Index
  def to_int = 8
end
class Plain; end

list = ["%.1f", "%d", 17]
p list[0] % Real.new
p list[1] % Whole.new, list[1] % Index.new
[["%05d", Index.new], [9, 4]].each { |f, x| p f % x }
p((list[0] % Plain.new rescue $!.class), (list[1] % Plain.new rescue $!.class))
p((list[2] % Plain.new rescue $!.class))
