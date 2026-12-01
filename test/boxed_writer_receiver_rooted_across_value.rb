# A writer statement on a boxed receiver that nothing else holds keeps the
# receiver alive while the assigned value runs a collection: a public
# writer reads the receiver's own ivar, a private writer's NoMethodError
# carries the receiver, and the store lands in the receiver, not in an
# object allocated after the collection.
class Conn
  attr_reader :request, :tag
  def initialize(t) = @tag = t
  private
  attr_writer :request
end
class Other
  attr_reader :request, :tag
  def initialize(t) = @tag = t
  def request=(v)
    @request = v
    $seen << @tag
  end
end
class Plain
  attr_accessor :request
end
$seen = []
$keep = []
def mk(i) = [Conn.new("conn-#{i}" * 3), Other.new("other-#{i}" * 3)][i % 2]
def churn
  GC.start
  junk = Array.new(500) { |k| "junk#{k}" * 8 }
  20.times { $keep << Plain.new }
  junk.size
end

raised = []
20.times do |i|
  mk(i).request = (churn; i)
rescue NoMethodError => e
  raised << e.receiver.tag
end
p raised.first(3), $seen.first(3)

raised = []
20.times do |i|
  mk(i).request = (churn; nil)
rescue NoMethodError => e
  raised << e.receiver.tag
end
p raised.first(3)

20.times { |i| [Plain.new, Other.new("o")][i % 2].request = (churn; i) }
p $keep.size, $keep.count { |o| !o.request.nil? }
