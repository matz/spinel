# An undefined name in an Integer argument (`Random.bytes(n + 1)`) raises NameError where the call runs, in a top-level
# method and in a block a method yields to as elsewhere; its operator call had no type there and the C did not build.
def show
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
def say(x) = (puts "eval #{x}"; x)
def fill = Random.bytes(n + 1)
def pick(a) = [1, 2, 3].first(a > 0 ? n + 1 : 2)

show { fill }
show { 5.instance_eval { fill } }
show { pick(0) }
show { pick(1) }
show { Random.bytes(n + 1) }
show { Random.urandom(n * 2) }
show { Random.rand(n - 1) }
show { Random.bytes(-n) }
show { rand(n + 1) }
show { Array.new(n + 1) }
show { "abc" * (n + 1) }
show { "abc"[n + 1] }
show { 5 + (n + 1) }
show { 2.5 * (n + 1) }
show { Integer.sqrt(n + 1) }

# the receiver and the arguments ahead of it run first
show { [say(1), 2].first(n + 1) }
show { "abc".center(say(9) + n) }
# not reached, asked about, or rescued
show { say(false) ? Random.bytes(n + 1) : :skipped }
show { defined?(n + 1).inspect }
show { (Random.bytes(n + 1) rescue "rescued") }

class Box
  begin
    Random.bytes(n + 1)
  rescue NameError => e
    puts e.message
  end
  def fill = [1, 2].each { |x| Random.bytes(n + x) }
  def self.fill = Random.bytes(n + 1)
end
show { Box.new.fill }
show { Box.fill }

# a class whose method_missing answers the name
class Answers
  def method_missing(name, *args) = name == :n ? 4 : super
  def respond_to_missing?(*) = true
  def fill = Random.bytes(n + 1).bytesize
end
show { Answers.new.fill }
show { fill }
