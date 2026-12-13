# A defined? or respond_to? on main of a top-level def the run may not make
# asks the program's respond_to_missing? where the def is not there, as
# CRuby's does: the def's version cell alone does not answer it.
module Answers
  def respond_to_missing?(name, all = false) = name == :q || super
end
class Object
  include Answers
end
ARGV.size > 0 && (def q; 1; end)
p defined?(q)
p respond_to?(:q, true)
p((q rescue :none))
