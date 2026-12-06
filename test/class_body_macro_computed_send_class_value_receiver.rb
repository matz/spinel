# A send of a run-time name on a Class value keeps the class methods of the
# name reachable, even where the receiver's classes answer none: the
# dispatch over a Class value's classes is written from every class that
# answers the name (Todo, which extends a module, among them), and each arm
# it writes must be compiled.
module Greet
end

class Todo
  extend Greet
  def self.label = :todo_label
end

class Ctl
end

NM = ARGV.size > 3 ? :label : :name
c = Ctl.new
p c.class.send(NM)
p Todo.label
