# is_a?, kind_of? and instance_of? of an exception of the program's own
# class with a class read out of a mixed Array: answered by the exception's
# class chain, as with the constant written in place.
module App
  class H < RuntimeError; end
  class B < App::H; end
end
class Other < StandardError; end
begin
  raise App::B
rescue App::H => e
  [App::H, App::B, RuntimeError, StandardError, Exception, Object, Other, ArgumentError, String].each do |k|
    c = [k, "s"][0]
    p [k, e.is_a?(c), e.kind_of?(c), e.instance_of?(c)]
  end
  p e.is_a?(App::H)
  begin
    e.is_a?(["s", App::H][0])
  rescue TypeError => t
    p t.message
  end
end
begin
  raise App::H, "m"
rescue App::H => e
  p e.is_a?([App::H, 1][0]), e.is_a?([App::B, 1][0])
end
