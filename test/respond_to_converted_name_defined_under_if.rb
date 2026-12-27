# respond_to? converts an object to the name with to_str before the test of the branch
class Name
  def to_str = ($n = ($n || 0) + 1; "unique_probe")
end
if ARGV.any?
  class Array
    def unique_probe = 1
  end
end
if ARGV.empty?
  class String
    def shout_all = 6
  end
end
class Loud
  def to_str = "shout_all"
end
p [].respond_to?(Name.new), $n, "s".respond_to?(Loud.new), [].respond_to?(Loud.new)
def ask(x, n) = x.respond_to?(n)
p ask([], Name.new), ask("s", Loud.new), ask("s", :shout_all), ask([], "size")
begin
  ask([], nil)
rescue TypeError => e
  puts e.message
end
