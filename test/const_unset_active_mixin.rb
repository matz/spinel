# The same reader can run on both sides of the first include. Object's
# constant is visible until the include actually runs.
V = 10
module Labels
  V = 30
end
class Reader
  V = 20 unless ARGV.empty?
  def self.read = V
  p read
  include Labels
  p read
end

# The later module is active but has not written the constant. Continue
# through the earlier active module before asking the superclass.
class Base
  V = 11
end
module Earlier
  V = 31
end
module Later
  V = 41 if ARGV.size > 2
end
class Child < Base
  include Earlier if ARGV.size != 1
  include Later if ARGV.size != 2
  V = 51 if ARGV.size > 3
  def self.read = V
end
p Child.read

# Without a local slot the outer include can itself be skipped.
class Alternate < Base
  include Earlier if ARGV.empty?
  include Later unless ARGV.empty?
  def self.read = V
end
p Alternate.read
