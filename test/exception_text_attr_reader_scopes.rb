# The superclass of a class with a message reader is looked up by scope:
# another class elsewhere has the same last name.
module Elsewhere
  class Failure; end
end

class Failure < StandardError; end

module Config
  class Oops < StandardError; end
end

module Later
  class Oops; end
end

class Client
  include Later
  include Config

  class Missing < Oops
    attr_reader :message

    def initialize(m) = @message = "missing #{m}"
  end
end

# (not an exception: its superclass is the one of the included module)
class Holder
  include Elsewhere

  class Note < Failure
    attr_accessor :message, :cause
  end
end

# (a class, and a module that has the superclass, reopened through another
# constant)
module Text; end
OtherText = Text
module OtherText
  class Wrong < StandardError; end
end

class Aliased < Text::Wrong
  attr_reader :message

  def initialize(m) = @message = "aliased #{m}"
end

class Reopened < StandardError
  def initialize(m) = @message = "reopened #{m}"
end
OtherReopened = Reopened
class OtherReopened
  attr_reader :message
end

[Client::Missing, Aliased, Reopened].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
n = Holder::Note.new
n.message = 1
n.cause = 2
p n.message, n.cause
