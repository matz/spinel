# A module's alias brought by an include the run decides keeps the name of the
# method it is an alias of.
module Voice
  def speak = 1
  alias say speak
  alias_method :tell, :say
end

class Bird
  include Voice if ARGV.empty?
end

m = Bird.new.method(:say)
p m.name, m.original_name, m.call
p Bird.new.method(:tell).original_name
p Bird.new.method(:speak).original_name
p Bird.instance_method(:say).original_name
p m.source_location.last, Bird.new.method(:tell).source_location.last
p Bird.new.method(:speak).source_location.last, Bird.instance_method(:say).source_location.last
