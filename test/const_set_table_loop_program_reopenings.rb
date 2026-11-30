# A class body's loop over an Array literal that names classes with
# const_set unrolls while Array#each is the builtin one. The program here
# reopens classes the ways a large one does, none of which reaches
# Array#each: a module included into Object, into Enumerable and into Array
# itself, all after Array's own each in the lookup, and a method of the
# program's own named class_eval, called with a block through a variable.
# CRuby defines One and Two, and so does Spinel.
module Stamp
  def stamp = "stamped"
end
class Object
  include Stamp
end
module Enumerable
  include Stamp
end
class Array
  include Stamp
end
class Batch
  def initialize = @sources = []
  def class_eval = yield(@sources)
  def sources = @sources
end
batch = Batch.new
batch.class_eval { |sources| sources << "attr_writer :name" }
module M
  class Base; end
  %w[One Two].each { |n| const_set(n, Class.new(Base)) }
end
p M.constants.sort
p M::One.superclass, M::Two.new.stamp, [1].stamp
p batch.sources
