# A superclass held in a constant that a begin writes beside its rescue
# LoadError clause: only one of the two writes ever runs.
begin
  require "json"
  Err = JSON::ParserError
rescue LoadError
  Err = StandardError
end
class MyErr < Err; def a = 1; end
class MyErr < Err; def b = 2; end
p MyErr.new("x").a, MyErr.new("x").b, MyErr.superclass
begin
  raise MyErr, "m"
rescue JSON::ParserError => e
  p e.message, e.class
end

class Fast; def initialize(x) = @x = x
  def x = @x; end
class Slow; def initialize(x) = @x = x
  def x = [@x]; end
begin
  require "set"
  Impl = Fast
rescue LoadError
  Impl = Slow
end
class User < Impl; end
p User.new(3).x, User.superclass

begin
  require "no_such_library_here"
  Other = Fast
rescue LoadError
  Other = Slow
end
class User2 < Other; end
p User2.new(3).x, User2.superclass

begin
  require "no_such_library_here"
  Bad = ArgumentError
rescue LoadError
  Bad = RangeError
end
class Bad2 < Bad; end
p Bad2.new("r").message, Bad2.superclass

if true
  Pick = Fast
else
  Pick = Slow
end
class User3 < Pick; end
p User3.new(4).x

Plain = JSON::GeneratorError
class Gen < Plain; end
p Gen.new("g").message, Gen.superclass
