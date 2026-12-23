# A class held in a value lists its methods where one of them is defined
# twice and called between the two defs through a value (so which version
# a call meets is known only at run time): the list holds the method once,
# with the class's other methods, as in CRuby.
class Job
  def run = 1
  def keep = 0
end
go = ->(o) { o.run }
p go.(Job.new)

class Job
  def run = 2
  def stop = 3
end
p go.(Job.new)
k = [Job, String][ARGV.size]
p k.public_instance_methods(false).sort
p k.instance_methods(false).sort
p k.instance_methods.include?(:stop)

# a subclass inherits the redefined method once
class Task < Job
  def own = 4
end
t = [Task, String][ARGV.size]
p t.public_instance_methods(false).sort
p (t.public_instance_methods - Object.public_instance_methods).sort
