# A prepend or an include in a `class << K` body takes effect where it runs:
# in a begin of the body, as a statement of it; under a condition that does
# not hold (or in a body under one), not at all.
module Logged
  def run = "logged " + super
end
module Extra
  def extra = :extra
end
class Svc
  def self.run = "run"
end
module Setup
  class << Svc
    begin
      prepend Logged
    ensure
      nil
    end
  end
  p Svc.run
end

class Off
  def self.run = "off"
end
p Off.run
class << Off
  prepend Logged if ARGV.size > 5
  include Extra unless ARGV.empty?
end
p Off.run, Off.respond_to?(:extra)

class Late
  def self.run = "late"
end
if ARGV.size > 5
  class << Late
    prepend Logged
  end
end
p Late.run

L = Logged
class Named
  class << self
    prepend L if ARGV.size > 5
    def run = "named"
  end
end
p Named.run
