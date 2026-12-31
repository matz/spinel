# spinel: needs-rbs-parser
# A default that also sets a local the body reads runs in the body, told by a
# private marker that the argument was left out. A signature that declared the
# parameter's type left no room for the marker: the default never ran, and the
# parameter was nil.
class Job
  #: (?due: String?) -> String
  def self.key(due: (left = true; nil))
    "#{left.inspect} #{due.inspect}"
  end

  #: (?String?) -> String
  def self.pos(due = (left = true; nil))
    "#{left.inspect} #{due.inspect}"
  end

  #: (?due: String) -> String
  def self.value(due: (left = true; "x"))
    "#{left.inspect} #{due.upcase}"
  end

  #: (?Integer) -> Integer
  def number(n = (left = 1))
    left ? n + left : n
  end

  #: (String, ?due: String, ?note: String?) -> String
  def two(name, due: "d", note: (left = true; nil))
    "#{name} #{due} #{note.inspect} #{left.inspect}"
  end
end

puts Job.key, Job.key(due: "a"), Job.key(due: nil)
puts Job.pos, Job.pos("a"), Job.pos(nil)
puts Job.value, Job.value(due: "a")
j = Job.new
puts j.number, j.number(5)
puts j.two("n"), j.two("n", due: "e", note: "f")
