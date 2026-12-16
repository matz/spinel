# spinel: gc-minor
# A literal in the first member must not suppress the barrier on a later
# allocating store. Repeat the stores after the holder has aged.
Row = Struct.new(:tag, :text) do
  def initialize(s) = super("row", s.upcase)
  def reset(s)
    initialize(s)
    self
  end
end

class Label
  attr_accessor :text
  def set = (@text = ("fixed"))
  def fill = (@text ||= "fallback")
  def replace
    @text = (puts "once"; "new".dup)
  end
end

row = Row.new("a")
label = Label.new
p label.fill, label.set
p(label.text = "writer")
p label.fill
label.text = nil
p label.fill
label.replace
label.text << "!"
10.times do |i|
  row.reset("r#{i}")
  Array.new(12) { |k| k.to_s }
end
p label.text, row.tag, row.text
