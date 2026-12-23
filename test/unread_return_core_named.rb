# A class method named as a core method (Job.run, as Thread#run) whose class
# or module no code holds as a value is entered only by the calls that name
# it: where none reads its value it is a void C function, as one of any
# other name is, and its branches (an Array, nil) box nothing. One whose
# value is read (declared void or not), whose module is a value, that a
# Method object runs, or whose name a builtin calls back keeps its answer.
$log = []

module Job
  def self.run(kind, xs)
    case kind
    when 0 then xs.each { |x| $log << x }
    else puts "job #{kind}"
    end
  end

  # a relay's value goes where Job.run's does
  def self.exec(xs)
    run(0, xs)
  end
end

class Batch
  def self.push(xs, on)
    xs.each { |x| $log << x } if on
  end

  class << self
    def append(xs)
      return if xs.empty?
      push(xs, true)
    end
  end
end

# declared void, and read all the same: the value is CRuby's
module Kept
  #: (Integer kind, Array[Float] xs) -> void
  def self.store(kind, xs)
    case kind
    when 0 then xs.each { |x| $log << x }
    else puts "kept #{kind}"
    end
  end
end

# a module held as a value: a call on the value reads it
module Held
  def self.update(kind, xs)
    xs.each { |x| $log << x } if kind == 0
  end
end

# a method a Method object runs
module Captured
  def self.fill(kind, xs)
    xs.each { |x| $log << x } if kind == 0
  end
end

# held as a value, though no call reads it
module Listed
  def self.insert(kind, xs)
    xs.each { |x| $log << x } if kind == 0
  end
end

# a name a builtin calls back on a value it is handed
module Shown
  def self.write(*parts)
    parts.each { |x| $log << x.size.to_f } if $log.size > 0
  end
end

Job.run(0, [1.0, 2.0])
Job.run(1, [1.0])
Job.exec([3.0])
Batch.push([4.0], false)
Batch.append([5.0])
Batch.append([])
p Kept.store(0, [6.0])
p Kept.store(1, [6.0])
held = [Held, 1][0]
p held.update(0, [7.0]) if held.is_a?(Module)
captured = Captured.method(:fill)
p captured.call(0, [8.0])
p captured.call(1, [8.0])
Listed.insert(0, [9.0])
p [Listed].size
Shown.write("a", "bcd")
p $log
