# respond_to? ignores a block: one forwarded with a name the run decides
# leaves the answer to the methods as they stand when it runs, as they are
# redefined and undefined.
def ask(object, name, &block)
  object.respond_to?(name, &block)
end

def ask_all(object, name, all, &block)
  object.respond_to?(name, all, &block)
end

def ask_literal(object, name)
  object.respond_to?(name) { raise "ran" }
end

def answers(object, name)
  p [ask(object, name), ask(object, name) { 1 }, ask_all(object, name, true), ask_literal(object, name)]
end

class Day
  def size = 1
  private def min = 0
end

class Moment < Day
end

answers([Day.new, 3][ARGV.size], "min")
answers([Moment.new, 3][ARGV.size], "min")
answers([Day.new, 3][ARGV.size], "size")

class Moment
  attr_reader :min
end

class Day
  undef_method :size
end

answers([Day.new, 3][ARGV.size], "min")
answers([Moment.new, 3][ARGV.size], "min")
answers([Day.new, 3][ARGV.size], "size")
