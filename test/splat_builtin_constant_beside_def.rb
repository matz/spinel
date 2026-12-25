# A splat of the run time's length into a builtin class's own method spreads by that method's counts, though the
# program has a method or a reader of the name elsewhere.
class Door
  attr_reader :mkdir
  def open = :door
  def exist?(a, b, c, d, e) = :never
end

def written(*a) = File.open(*a).class
def held(o, *a) = o.open(*a)
def there(o, *a) = o.exist?(*a)

p written(__FILE__), written(__FILE__, "r")
p held([File, 1][ARGV.size], __FILE__).class
p held([Dir, 1][ARGV.size], ".").class
p held([Door.new, File][ARGV.size])
p there([File, 1][ARGV.size], __FILE__), there([File, 1][ARGV.size], "no such file")
sym = [:open, :to_s][ARGV.size].to_proc
p sym.call([File, 1][ARGV.size], __FILE__).class
begin
  held([File, 1][ARGV.size])
rescue ArgumentError => e
  puts e.message
end
