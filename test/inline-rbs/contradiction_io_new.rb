# spinel: not-cruby -- an IO annotation a program class contradicts is refused
# A program class passed to Client.new, whose initialize is annotated (IO),
# is reported as the annotation's, by the name of initialize.
class Other
  def close = nil
end

class Client
  #: (IO) -> void
  def initialize(io) = @io = io

  def close = @io.close
end

Client.new($stdout).close
Client.new(Other.new).close
