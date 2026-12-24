# An attribute of an exception class whose superclass has a method_missing is
# read from the current exception, however it is reached.
class Hooked < StandardError
  def method_missing(n, *a) = [:hooked, n, a]
end
class Holds < Hooked
  attr_accessor :zork
  attr_reader :key
  def initialize(*)
    super
    @key = 7
  end
end

def current = $!.zork

begin
  raise Holds
rescue
  p $!.zork, $!.key, current
  $!.zork = 3
  p $!.zork, $!&.zork
  [1].each { p $!.key }
end

begin
  begin
    raise Holds
  ensure
    p $!.zork, $!.key
  end
rescue => e
  p e.key
end

begin
  begin
    raise Holds
  rescue
    raise "outer"
  end
rescue
  p $!.cause.key, $!.cause.zork
end

begin
  raise Holds
rescue
  p $!.other(1)
end
at_exit do
  raise Holds
rescue
  p $!.zork, $!.key
end
