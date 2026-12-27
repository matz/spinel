# `e.method(:name)` on a rescued exception answers the Method where the
# exception's own class (or a parent, or a module it includes) defines the
# name, and raises NameError where no class does.
module Tagged
  def tag = :tagged
end
class AppError < StandardError
  include Tagged
  attr_reader :list
  def list=(v)
    @list = [v]
  end
  def hello(x) = "hello #{x}"
end
class Deep < AppError
  def deep = :deep
end

[AppError, Deep].each do |k|
  begin
    raise k
  rescue StandardError => e
    e.method(:list=).call(6)
    p e.list
    p e.method(:hello).call(1)
    p e.method(:tag).call
    # (a name of a subclass alone: NameError on the parent)
    begin
      p e.method(:deep).call
    rescue NameError => n
      puts n.class
    end
    begin
      e.method(:nowhere)
    rescue NameError => n
      puts n.class
    end
  end
end

# one exception class defining a name leaves every other exception without it
class Keyed < StandardError
  def key = :mine
end
[Keyed.new, RuntimeError.new, AppError.new, LoadError.new].each do |x|
  begin
    raise x
  rescue Exception => e
    begin
      p e.method(:key).call
    rescue NameError => n
      puts n.class
    end
  end
end

# a nested class, a KeyError's subclass, and a name no class has
module Outer
  class Inner < StandardError
    def inner = 3
  end
end
class Keyish < KeyError; end
begin
  raise Outer::Inner
rescue StandardError => e
  p e.method(:inner).call
  p e.method(:message).call
  begin
    e.method(:nowhere)
  rescue NameError => n
    puts n.class
  end
end
begin
  raise Keyish, "k"
rescue StandardError => e
  p e.method(:key).arity
  p e.method(:receiver).arity
  begin
    e.method(:path)
  rescue NameError => n
    puts n.class
  end
end

# a KeyError's gated name defined only under a condition that did not run is not the class's
class Unmade < StandardError
  if ARGV.size > 9
    def key = :unmade
  end
end
begin
  raise Unmade
rescue StandardError => e
  begin
    e.method(:key)
    puts "a Method"
  rescue NameError => n
    puts n.class
  end
end
