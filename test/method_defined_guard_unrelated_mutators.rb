# date's `def to_date ... end unless method_defined?(:to_date)` on Time,
# loaded after code that may define methods but cannot reach Time:
# a reader loop in a program class's body, and a computed send with no
# argument. The guard is decided at compile time, as CRuby's run does.
class Job
  COLUMNS = %w[id name].each { |column| define_method(column) { "v_#{column}" } }
end

class Probe
  def hello = "hi"
end

def run(t, m) = t.send(m)

p run(Probe.new, :hello)

require "date"

j = Job.new
p [j.id, j.name, Job::COLUMNS]
p Time.at(0).utc.to_date
p Time.at(0).utc.to_datetime.year
p Time.method_defined?(:to_date)
