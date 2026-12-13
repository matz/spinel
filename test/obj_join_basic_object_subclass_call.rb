# Two subclasses of a class rooted at BasicObject, held in one slot, and a
# call only the subclasses define: held as their class, the call would run
# the subclasses' dispatch, which a family under BasicObject alone does not
# get, and raised NoMethodError. The slot stays boxed and the call answers.
class Gauge < BasicObject
end
class Volt < Gauge
  def read = 1.0
end
class Amp < Gauge
  def read = 3.0
end
x = ARGV.empty? ? Volt.new : Amp.new
p x.read
y = ARGV.empty? ? Amp.new : Volt.new
p y.read
