# The same beside a reader of the name alone, no method of it
class Door
  attr_reader :open
  def initialize = @open = true
end
def call(o, *a) = o.open(*a)

p Door.new.open
p call([File, 1][ARGV.size], __FILE__).class
p call([Dir, 1][ARGV.size], ".").class
