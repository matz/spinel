# A `**h` into Time's keyword constructors beside a module of the program's
# that is named Time too: the call that names the core class takes its
# keywords, and the call that names the program's module is the module's.

module Clock
  module Time
    def self.new(*args, **opts) = [:own, args, opts]

    # (the core class, named from inside the module of its name)
    def self.core(*args, **opts)
      time = ::Time
      time.public_send(:new, *args, **opts)
    end
  end

  def self.own(**opts) = Time.new(1, **opts)
  def self.sent(**opts) = Time.public_send(:new, 2, **opts)
  def self.rooted(**opts) = ::Time.new(2024, 1, 2, **opts)
end

class App
  include Clock

  def own(**opts) = Time.new(3, **opts)
  def rooted(**opts) = ::Time.public_send(:new, 2024, 3, 4, **opts)
end

def bare(**opts) = Time.new(2024, 5, 6, **opts)
def at(secs, **opts) = Time.at(secs, **opts)
def now(**opts) = Time.now(**opts)

p Clock.own
p Clock.own(in: "+09:00")
p Clock.sent(in: "Z")
p App.new.own(precision: 3)

t = Clock.rooted
puts t.year, t.day
puts Clock.rooted(in: "+09:00").utc_offset
puts Clock::Time.core(2024, 7, 8).month
puts Clock::Time.core(2024, 7, 8, in: "-05:00").utc_offset
puts App.new.rooted.month
puts App.new.rooted(in: "+01:00").utc_offset
puts bare.day
puts bare(in: "+09:00").utc_offset
puts at(0, in: "+09:00").hour
puts at(0, in: "UTC").year
puts now(in: "+09:00").utc_offset
puts now.class

begin
  bare(nope: 1)
rescue ArgumentError => e
  puts e.message
end

# A constant ahead of the `**` operand is read first.
YEAR = 2024
def next_year = (Object.const_set(:YEAR, 2025); {})
puts ::Time.new(YEAR, 1, 2, **next_year).year
puts YEAR

# A global or a class variable is a positional the split takes, read first too.
$year = 2024
def later = ($year = 2030; {})
puts ::Time.new($year, 1, 2, **later).year
puts $year
puts Time.at($year, **{ in: "UTC" }).year
class Stamp
  @@year = 2024
  def self.later = (@@year = 2040; {})
  def self.make = ::Time.new(@@year, 1, 2, **later)
  def self.zoned(**opts) = Time.new(@@year, 3, 4, **opts)
end
puts Stamp.make.year
puts Stamp.zoned(in: "+09:00").utc_offset
