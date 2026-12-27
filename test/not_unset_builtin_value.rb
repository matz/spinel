# `!v` is true where v holds nil, whatever class its other values have. It
# was false for an unset Regexp, Enumerator, Thread, Method and others,
# though `if v` read the same nil as false.
class Slot
  attr_reader :re, :en, :th, :qu, :mu, :cv, :ra, :di, :me, :um, :cu, :tr
  def initialize(on)
    return unless on
    @re = /a/
    @en = [1].each
    @th = Thread.new { 1 }
    @qu = Queue.new
    @mu = Mutex.new
    @cv = ConditionVariable.new
    @ra = Random.new(1)
    @di = Dir.new(".")
    @me = 1.method(:+)
    @um = Integer.instance_method(:+)
    @cu = proc { |a, b| a }.curry
    @tr = Time.at(0)..Time.at(1)
  end
end

[false, true].each do |on|
  s = Slot.new(on)
  p !s.re, !s.en, !s.th, !s.qu, !s.mu, !s.cv
  p !s.ra, !s.di, !s.me, !s.um, !s.cu, !s.tr
  re = s.re
  p !!re, (not re), (!re ? :unset : :set), (re ? :set : :unset)
end

# the receiver runs once
def pick(n)
  puts "pick"
  n > 0 ? /b/ : nil
end
p !pick(0)
p !pick(1)
