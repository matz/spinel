# An alias of an alias, each written in its own file, the first required
# from the second.
require_relative "subclass_queue_across_files/base"
SecondAlias = BaseAlias
class Jobs < SecondAlias
  def push(item) = super([:job, item])
end
jobs = Jobs.new
jobs.push(1)
p jobs.pop, Jobs.superclass
