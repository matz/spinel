# A Proc that is a parameter's default in a method a class takes from a module is called with what any Proc passed there may be,
# a Float too: the class's copy of the default was not counted as one, and read a Float as 0.
module Waiting
  def wait(n, sleeper: ->(s) { s * 2 }, other: ->(s) { [s] }) = [sleeper.call(n), other.call(n)]
  def pause(n, sleeper = ->(s) { s * 2 }) = sleeper.call(n)
end

class Job
  include Waiting
end

p Job.new.wait(0.075), Job.new.wait(3), Job.new.pause(0.5), Job.new.pause(4)

module Later
  include Waiting
end

class Task
  include Later
end

class Chore < Task; end

p Task.new.wait(0.25), Chore.new.pause(0.75), Chore.new.wait(2)
