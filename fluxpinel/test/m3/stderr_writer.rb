# $stdout and $stderr take what responds to write, by method_missing too
require "delegate"
require "stringio"

class Missing
  attr_reader :got
  def initialize = @got = []
  def method_missing(name, *args) = name == :write ? @got.concat(args) : super
  def respond_to_missing?(name, all = false) = name == :write || super
end

class Private
  private def write(*) = 0
end

class Said
  def respond_to?(name, all = false) = name == :write
end

def taken
  yield
  STDOUT.puts "taken"
rescue TypeError => e
  STDOUT.puts e.message
end

missing = Missing.new
taken { $stderr = missing }
warn "by method_missing"
sink = StringIO.new
taken { $stderr = SimpleDelegator.new(sink) }
warn "by delegator"
taken { $stderr = Private.new }
taken { $stdout = Private.new }
taken { $stderr = 1 }
taken { $stderr = Said.new }
$stderr = STDERR
STDOUT.puts missing.got.inspect, sink.string.inspect

# a private or protected method does not stop respond_to_missing?
class Hidden
  private def write(*) = 0
  protected def guarded = 1
  def respond_to_missing?(name, all = false) = name == :write || name == :guarded || name == :puts || super
end

hidden = Hidden.new
STDOUT.puts hidden.respond_to?(:write), hidden.respond_to?(:guarded), hidden.respond_to?(:puts)
STDOUT.puts hidden.respond_to?(:write, true), hidden.respond_to?(:other)
STDOUT.puts defined?(hidden.write).inspect, defined?(hidden.guarded).inspect, defined?(hidden.puts).inspect
STDOUT.puts hidden.method(:write).call
[:write, :puts].each do |name|
  hidden.public_method(name)
rescue NameError => e
  STDOUT.puts e.name
end
taken { $stderr = hidden }
$stderr = STDERR
taken { $stdout = hidden }
$stdout = STDOUT
