# A class held in a value lists its methods from an exit handler, which
# runs once the load is over: every class body has run by then, those
# that come after the handler's registration and the load's last
# statement included.

# a registry the inherited hook fills, listed from a method only the
# handler calls, with the class as the load's last statement
class Registry
  @@kinds = []
  def self.inherited(k)
    super
    @@kinds << k
  end
  def self.report
    @@kinds.each { |k| p k.public_instance_methods(false).sort }
  end
end
at_exit { Registry.report }

# listed in the handler's own block, registered before the classes
seen = []
at_exit do
  seen.each { |k| p [k.name, k.instance_methods(false).sort] }
end

# an END body, the class reopened after it
later = []
END { later.each { |k| p k.public_instance_methods(false).sort } }

# a handler a method registers, listing through a lambda made there (the
# method answers nil: the handler's Proc, at_exit's answer, is not kept)
def watch(list)
  at_exit do
    lister = lambda { |k| k.public_instance_methods(false).sort }
    list.each { |k| p lister.(k) }
  end
  nil
end
watched = []
watch(watched)

# an exit that never runs during the load ends no part of it: one in a
# method only a trap the load never sets calls, and a handler's own
def on_interrupt = exit(1)
def install_trap = trap("USR2") { on_interrupt }
at_exit { exit(0) if ARGV.size > 9 }

class Plain
  def first = 1
  private def hidden = 2
end
seen << Plain
later << Plain
watched << Plain

class Plain
  def second = 3
end

class Job < Registry
  def run_a = 1
  def run_b = 2
end
