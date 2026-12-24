# Gem::Deprecate, which a gem extends to mark a method as deprecated
$stderr = $stdout
class Legacy
  def old(a, b: 2) = [a, b, block_given? ? yield : nil]
  def gone = :gone
  def major = :major

  class << self
    def build(x) = [:built, x]

    extend Gem::Deprecate
    deprecate :build, "Legacy.make", 2031, 4
  end

  extend Gem::Deprecate
  deprecate :old, "Legacy#new_one", 2030, 12
  deprecate :gone, :none, 2030, 1
  rubygems_deprecate :major, "Legacy#minor", "9"
end
l = Legacy.new
class << $stdout
  def write(*s) = super(*s.map { |x| x.gsub(__FILE__, "FILE") })
end
p l.old(1, b: 3) { 4 }
p l.old({ c: 1 })
p l.gone, l.major, Legacy.build(1)
Gem::Deprecate.skip_during { p l.gone, Gem::Deprecate.skip }
p Gem::Deprecate.skip
