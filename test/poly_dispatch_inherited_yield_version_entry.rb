# A yielding method a subclass inherits, called with a block on a receiver
# of two such subclasses (a boxed value), runs through each subclass's arm
# of the dispatch. Where the program makes version entries for the name
# (a runtime `require` and a `__send__` of a name not known until run
# time, in OP below: never called, as the compiler decides on the
# program's shape alone; without OP the bug does not reproduce), each
# subclass has an entry of its own for the inherited method, with no
# proc-form clone: the dispatch had no arm to call for it and raised
# NoMethodError. The entry runs its ancestor's clone, as the
# ancestor's own entry does, with the receiver cast to the ancestor's
# class.
class OP
  class Finder
    def search(id = :to_s)
      __send__(id)
    end
  end
  OFFICIOUS = proc do |parser|
    Switch::RequiredArgument.new do |arg|
      puts parser.candidate(arg)
    end
  end
  def visit(*args)
    Finder.new.search(*args)
  end
  def candidate(word = 1)
    visit
    require 'shellwords'
  end
end
class Core
  def initialize(h) = @h = h
  def ls
    layout = @h ? ALayout.new : BLayout.new
    layout.each_line { |line, widths| p [line, widths] }
    layout.each_cell(10) { |cell, n| p [cell, n] }
  end
  Option = Struct.new(:flags, :desc)
end
class Layout
  def each_line
    yield 1, 2
    yield 3, 4
  end

  def each_cell(n)
    yield self.class.name, n
  end
end
class ALayout < Layout; end
class BLayout < Layout; end
Core.new(true).ls
Core.new(false).ls
