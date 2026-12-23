require "stringio"
# a block on the super would be dropped
$events = []
class N < StringIO
  def initialize_copy(o); super(o, &($events << :before; nil)); end
end
p N.new(+"a").dup.read
