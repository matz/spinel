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

# held boxed, a send keeps BasicObject's answer: no #send or #public_send,
# only __send__
class Probe < BasicObject
end
class Volts < Probe
  def peak = 4
end
class Amps < Probe
  def peak = 5
end
z = ARGV.empty? ? Volts.new : Amps.new
p((z.send(:peak) rescue :no_send))
p((z.public_send(:peak) rescue :no_public_send))
p z.__send__(:peak)

# a remove_method ahead of the call leaves the class without the method
class Sensor < BasicObject
  def level = 0
  remove_method :level
end
class Hot < Sensor
  def level = 7
end
class Cold < Sensor
  def level = 8
end
w = ARGV.empty? ? Hot.new : Cold.new
p w.level
