# A write of the message on a rescued exception is read back from a class that
# has the reader too.
class Own < StandardError
  attr_accessor :message

  def initialize(m) = @message = "own #{m}"
end

class Parent < StandardError
  def message = "base"
end

class Under < Parent
  attr_accessor :message

  def initialize(m) = @message = "under #{m}"
end

class Child < Parent
  attr_accessor :message
end

module App
  class Base < StandardError
    def message = "app base"
  end

  class Child < self::Base
    attr_accessor :message
  end
end

[Own, Under, Child, App::Child].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
    e.message = "changed"
    p e.message
  end
end

# (the names are a splat: the write is read back, or it raises)
class Splat < Parent
  NAMES = %i[message]
  attr_accessor(*NAMES)
end

[Splat, Child].each do |k|
  begin
    raise k, "x"
  rescue => e
    begin
      e.message = "changed"
      p e.message == "changed"
    rescue NoMethodError
      p true
    end
  end
end
