# A splat and a `&block` together on a builtin class, by its constant and by a value that may be it: the class method
# takes the list spread, and the block with it.
class Doc
  def open(*a, &b) = [:open, a, b&.call(1)]
  def exist?(*a, &b) = [:exist, a, b&.call(1)]
end
class Call
  attr_reader :on, :args
  def initialize(on, args)
    @on = on
    @args = args
  end
  def run(name, &block) = on.__send__(name, *args, &block)
end
p Call.new(Doc.new, [1, 2]).run(:open) { |x| x + 1 }
p Call.new(Doc.new, [1, 2]).run(:open)
p Call.new(File, ["/dev/null"]).run(:open) { |f| f.class }
p Call.new(File, ["/dev/null"]).run(:open).class
p Call.new(File, ["/dev/null"]).run(:exist?) { |f| f.class }

def opened(*a, &b) = File.open(*a, &b)
p opened("/dev/null") { |f| f.class }
p opened("/dev/null").class

class Text
  def split(*a, &b) = [:split, a, b&.call(1)]
end

def halves(*a, &b) = File.split(*a, &b)
p halves("/a/b") { |x| x }
p halves("/a/b")
p Call.new(File, ["/a/b"]).run(:split) { |x| x }
p Call.new(Text.new, [1]).run(:split) { |x| x }
p Call.new("a b", [" "]).run(:split)
