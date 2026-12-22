# module_function, private and the other visibility words naming a method
# that a def under a run-time condition makes: where the branch ran, the
# word takes the method (a module's copy of a mixin's method included);
# where it did not, the word raises NameError where it runs.

module Ran
  def nc = :nc if ARGV.empty?
end
module RanFn
  include Ran
  module_function :nc
end
p RanFn.nc

module Both
  if ARGV.empty?
    def both = :then
  else
    def both = :else
  end
end
module Outer
  module BothFn
    include Both
    module_function :both
  end
end
p Outer::BothFn.both

module Skipped
  def late = :late unless ARGV.empty?
end
begin
  module Outer
    module SkippedFn
      include Skipped
      module_function :late
    end
  end
rescue NameError => e
  puts e.message
  p e.name
end
begin
  p Outer::SkippedFn.late
rescue NoMethodError => e
  puts e.message
end

module OwnSkipped
  def own = :own unless ARGV.empty?
end
begin
  module OwnSkipped
    module_function :own
  end
rescue NameError => e
  puts e.message
end

class Hidden
  def pc = :pc unless ARGV.empty?
end
begin
  class Hidden
    private :pc
  end
rescue NameError => e
  puts e.message
end
begin
  Hidden.new.pc
rescue NoMethodError => e
  puts e.message.sub(/ #<.*/, "")
end

class Shown
  def sc = :sc if ARGV.empty?
  private :sc
end
begin
  Shown.new.sc
rescue NoMethodError => e
  puts e.message.sub(/ #<.*/, "")
end
p Shown.new.send(:sc)
