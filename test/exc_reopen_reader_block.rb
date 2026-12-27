# A program class's own attr_reader, below a reopened exception's yielding
# method of the name, runs and ignores the call's block.

class StandardError
  def tag = yield("reopened")
  def wrap = yield("wrap")
end

class Tagged < StandardError
  attr_reader :tag

  def initialize(tag = "mine")
    super("tagged")
    @tag = tag
  end
end

class Sub < Tagged
end

t = Tagged.new
p t.tag { "ignored" }
p t.tag { |x| raise "ran #{x}" }
p t.wrap { |x| x + "!" }
p Sub.new("sub").tag { "ignored" }
p RuntimeError.new("r").tag { |x| x + "?" }

begin
  raise Tagged
rescue Tagged => e
  p e.tag { "ignored" }
  p e.wrap { |x| x + "!" }
end

begin
  raise Sub, "s"
rescue => e
  p e.tag { "ignored" }
  p e.wrap { |x| x + "!" }
end

begin
  raise ArgumentError, "a"
rescue => e
  p e.tag { |x| x + "." }
end
