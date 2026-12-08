# An include or extend of a builtin module under a condition the run decides
# is allowed where the ancestry holds the module already, as far as the
# class records tell: Kernel through Object, Comparable a superclass
# includes, Enumerable behind an Array. It changes nothing whether it runs
# or not.
class Plain
  include Kernel if ARGV.empty?
  def hi = format("%d", 7)
end
p Plain.include?(Kernel)
p Plain.new.hi

class Base
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
end
class Sub < Base
  include Comparable if ARGV.empty?
end
p Sub.include?(Comparable)
p Sub.new(1) < Sub.new(2)
p Sub.new(5).clamp(Sub.new(1), Sub.new(3)).v

class List < Array
  include Enumerable unless ARGV.any?
end
l = List.new([3, 1, 2])
p List.include?(Enumerable)
p l.sort
p l.map { |x| x * 2 }
