# The protocol passes one positional argument. Reject a bad signature
# before running the body, even through the no-block clone of a yielder.
class NoKeys
  def deconstruct_keys
    puts "unreachable"
    nil
  end
end

class Keyword
  #: (?keys: untyped) -> untyped
  def deconstruct_keys(keys: nil)
    yield if block_given?
    puts "unreachable"
    {a: 1}
  end
end

[NoKeys.new, Keyword.new, 0].each do |v|
  begin
    p(case v; in {a:} then a; else :miss; end)
  rescue ArgumentError => e
    puts e.message
  end
end

begin
  p(case NoKeys.new; in {a:} then a; else :miss; end)
rescue ArgumentError => e
  puts e.message
end
begin
  p((Keyword.new in {a:}))
rescue ArgumentError => e
  puts e.message
end
