# A module with a message reader in a builtin exception, by an include, from a
# loop or in a text: the exceptions of the other classes keep their text, also
# beside a class of the program that has the module.
module Coded
  attr_reader :message
end

module Outer
  include Coded
end

class ArgumentError
  include Outer
end

module Looped
  attr_reader :message
end

class Exception
  [Looped].each { |m| include m }
end

module Texted
  attr_reader :message
end

class Exception
  class_eval "include Texted"
end

class Uses < StandardError
  include Looped
  include Texted
end

class Own < StandardError
  attr_reader :message

  def initialize(m) = @message = "own #{m}"
end

class Mine < StandardError; end

class Under < ArgumentError
  attr_reader :message

  def initialize(m) = @message = "under #{m}"
end

begin
  raise "plain"
rescue => e
  p e.message
end
begin
  [].fetch(3)
rescue IndexError => e
  p e.message
end
[Mine, Own, Under].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
