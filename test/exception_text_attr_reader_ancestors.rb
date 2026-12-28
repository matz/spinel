# The superclass of a class with a message reader is a constant of an
# ancestor of the class around it: the first in Ruby's order counts.
module Common
  class Base; end
end

module Old
  include Common
  class Base < StandardError; end
end

module New
  include Common
end

# (New, Old, Common)
class Shared
  include Old
  include New

  class Error < Base
    attr_reader :message
    def initialize(m) = @message = "shared #{m}"
  end
end

# (New2, Common: the second include of Common leaves it where it is)
module New2
  class Base < StandardError; end
end

class Again
  include Common
  include New2
  include Common

  class Error < Base
    attr_reader :message
    def initialize(m) = @message = "again #{m}"
  end
end

class Prepended
  prepend New2
  include Common

  class Error < Base
    attr_reader :message
    def initialize(m) = @message = "prepended #{m}"
  end
end

# (by a path the class's own constant comes ahead of a prepended module's)
class Holder
  prepend Common
  class Base < StandardError; end
end

class Pathed < Holder::Base
  attr_reader :message
  def initialize(m) = @message = "pathed #{m}"
end

# (a class under a builtin module)
class Math::Failure < StandardError; end

class Child < Math::Failure
  attr_reader :message
  def initialize(m) = @message = "child #{m}"
end

[Shared::Error, Again::Error, Prepended::Error, Pathed, Child].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
