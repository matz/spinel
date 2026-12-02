# A boxed `send` whose name the run gives, in a program with a blank-slate
# class (an explicit BasicObject descent) that defines method_missing more
# than once: the blank-slate guard of the Object/Kernel call asks the class
# for its method_missing, and the version lookup read the send's literal
# name -- none, the name is computed -- as a presence reader's, and the
# compiler crashed (SIGSEGV in ct_version_at).
class Blank < BasicObject
  def hi = 1
  def method_missing(name, *) = "blank:#{name}"
end
class Blank
  def method_missing(name, *) = "blank2:#{name}"
end
class Plain
  def go = 2
  def method_missing(name, *) = "plain:#{name}"
  def respond_to_missing?(*) = true
end
class Other
  def go = 3
  def method_missing(name, *) = "other:#{name}"
  def respond_to_missing?(*) = true
end
x = [Plain.new, Other.new].sample
n = [:go, :zzz].sample
r = x.send(n)
puts [2, 3, "plain:zzz", "other:zzz"].include?(r)
puts Blank.new.hi
puts Blank.new.zap
