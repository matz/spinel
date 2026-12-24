# An exception shows itself through the #inspect of its own class wherever it
# is held as any exception: a rescued value, an element, a reopened builtin's.
class My < StandardError
  def inspect = "my(#{message})"
end
class Sub < My; end
class Plain < StandardError; end
module Shown
  def inspect = "shown"
end
class Mixed < StandardError
  include Shown
end

[My, Sub, Plain, Mixed].each do |k|
  begin
    raise k, "a"
  rescue => x
    puts x.inspect, "#{x.inspect}"
    p x
    p [x], {k: x}
  end
end

def show(e) = p(e)
show(My.new("m"))
show(RuntimeError.new("r"))
begin
  raise "outer"
rescue
  begin
    raise My, "inner"
  rescue => e
    p e.cause, e
  end
end
p $!
