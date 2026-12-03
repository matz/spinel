# A #to_json whose answer the analysis types as a boxed value -- a Struct's
# member, an attribute that may be nil, a poly slot -- is dispatched by the
# json hook, which checks the answer at run time as CRuby's generator does
# (TypeError for anything but a String); the hook took only a String-typed
# or a no-value answer, and wrote such an object by its #to_s.
require "json"
Frag = Struct.new(:json) do
  def to_json(state = nil) = json
end
class Cached
  def initialize(s) = @s = s
  def to_json(*) = @j ||= %("#{@s}")
end
class Bad
  def to_json(*) = 1
end
class Multi
  def initialize(k) = @k = k
  def to_json(*) = @k == 1 ? %("one") : @k
end
f = Frag.new("[1, 2]")
puts JSON.generate([f, { "k" => f }, Cached.new("c"), Multi.new(1)])
puts JSON.generate({ "f" => Frag.new("{}") })
[Bad.new, Multi.new(2), [Frag.new(nil)]].each do |v|
  begin
    puts JSON.generate(v)
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end
