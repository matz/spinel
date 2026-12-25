# a visibility word given a constant or a local holding Symbols, or an each
# over them, closes those methods as the literals would
class Box
  def a = "a"
  def b = "b"
  def c = "c"
  def d = "d"
  def e = "e"
  def open_one = "o"
  HIDDEN = [:a]
  private HIDDEN
  one = :b
  private one
  rest = [:c]
  private(*rest)
  [:d].each { |m| private m }
  HELD = %i[e]
  def held = HELD
  HELD.each { |m| protected m }
end

x = Box.new
%w[a b c d e open_one].each { |n| p [n, x.respond_to?(n), x.respond_to?(n, true)] }
[-> { x.a }, -> { x.b }, -> { x.c }, -> { x.d }, -> { x.e }, -> { x.open_one }, -> { x.send(:a) }].each do |l|
  begin
    puts l.call
  rescue NoMethodError => err
    puts err.message
  end
end
p x.held

# a block with a second parameter keeps its default's effect, and a call
# between a list's write and the word leaves the list to the run
class Defaults
  def a = 1
  [:a].each { |m, unused = puts("default")| private m }
end
class Changed
  def a = 1
  def b = 2
  LIST = [:a]
  def self.helper
    LIST.replace([:b])
    :a
  end
  public helper
  private LIST
end
p Changed.new.respond_to?(:a)
