require_relative "strformat"
class Pattern
  def to_str = "<%s>"
end

p FormatValues.render("%05d|%s|%-4s|", 42, "x", :y)
p FormatValues.render("%s", "東京")
p FormatValues.render("plain")
p FormatValues.render("%p %x", nil, 255)
p FormatValues.render(Pattern.new, 1)
p FormatValues.render("%2$s %1$s", "a", "b")
p FormatValues.render("%{name}", {name: "ruby"})
p FormatValues.render("a\0%s", "b")
begin
  p FormatValues.render("%d %d", 1)
rescue ArgumentError => e
  p e.message
end
begin
  p FormatValues.render("%d", "x")
rescue ArgumentError => e
  p e.message
end
begin
  p FormatValues.render(42)
rescue TypeError => e
  p e.message
end

# the format's to_str, private or through method_missing too
class Hidden
  private def to_str = "[%s]"
end
class Missing
  def respond_to_missing?(name, all) = name == :to_str
  def method_missing(name, *args) = name == :to_str ? "(%s)" : super
end
class Refusing
  def to_str = "no"
  def respond_to?(name, all = false) = false
end
class Wrong
  def to_str = 1
end
p FormatValues.render(Hidden.new, 1), FormatValues.render(Missing.new, 2)
[Refusing, Wrong, Object].each do |c|
  p FormatValues.render(c.new, 1)
rescue TypeError => e
  p e.message
end

# to_s runs without the extension lock: a thread in it may format too.
class Threaded
  def to_s = Thread.new { FormatValues.render("<%s>", "in") }.join(10)&.value || "stalled"
end
class Leaving
  def initialize(how) = @how = how
  def to_s
    raise ArgumentError, "from to_s" if @how == :raise
    throw :out, "thrown"
  end
end
p FormatValues.render("%s %s", Threaded.new, "out")
begin
  FormatValues.render("%s", Leaving.new(:raise))
rescue ArgumentError => e
  p e.message
end
p catch(:out) { FormatValues.render("%s", Leaving.new(:throw)) }
p Thread.new { FormatValues.render("%s", Threaded.new) }.join(20)&.value
