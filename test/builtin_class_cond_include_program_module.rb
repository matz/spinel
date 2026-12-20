# A program module included into a builtin class under a condition the run
# decides: its methods reach the builtin's values where the include ran,
# and respond_to? reads the same.
module Flag
  def flag? = true
  def twice = self * 2
end
class Integer
  if ARGV.empty? then include Flag end
end
p 3.flag?
p 3.respond_to?(:flag?)
p 4.twice

module SFlag
  def sflag = "s:#{self}"
end
class String
  if ARGV.empty? then include SFlag end
end
p "a".sflag

module NoFlag
  def nflag = 1
end
class Integer
  include NoFlag if ARGV.size > 3
end
p 3.respond_to?(:nflag)
begin; p 3.nflag; rescue NoMethodError => e; puts e.message; end

module Lbl
  def label = "L#{self}"
end
p 5.respond_to?(:label)
class Integer
  include Lbl unless ARGV.size > 3
end
p 5.label

module Sz
  def sz2 = size * 2
end
class Array
  if ARGV.empty? then include Sz end
end
p [1, 2, 3].sz2

module Half
  def half = self / 2
end
class Float
  include Half if ARGV.empty?
end
p 3.0.half

module Over
  def to_s = "over"
end
class Integer
  include Over if ARGV.empty?
end
p 3.to_s
