# Exception#backtrace_locations: Thread::Backtrace::Location objects of the
# frames Exception#backtrace answers (a release build's raise point's).
class Gauge
  def read = raise(ArgumentError, "no reading")

  def each_dial
    [1, 2].each { |d| raise "dial #{d}" if d == 2 }
  end

  def self.calibrate = raise(RangeError, "off")
end

def show(loc)
  p [loc.path, loc.lineno, loc.label, loc.base_label]
  puts loc.to_s
  p loc
  p loc.absolute_path == File.expand_path(loc.path)
  p loc.class
end

def first_location
  yield
rescue => e
  e.backtrace_locations
end

show(first_location { Gauge.new.read }.first)
show(first_location { Gauge.new.each_dial }.first)
show(first_location { Gauge.calibrate }.first)
show(first_location { raise "at the top level" }.first)
show(first_location { {a: 1}.fetch(:b) }.first)

# a re-raise keeps the first raise's location
locs = first_location do
  begin
    Gauge.new.read
  rescue => e
    raise e
  end
end
show(locs.first)

# find and first over the Array
locs = first_location { Gauge.new.each_dial }
p locs.empty?
p locs.find { |l| l.label.include?("Gauge") }.lineno
p locs.first(1).map(&:base_label)
p locs.map(&:lineno).first

# none for an exception never raised, nor for one given its backtrace
p ArgumentError.new("never").backtrace_locations
given = RuntimeError.new("given")
given.set_backtrace(["x.rb:1:in 'y'"])
p given.backtrace_locations

# the Array is kept on the exception: a later call answers the same one
begin
  Gauge.new.read
rescue => e
  e.backtrace_locations.unshift "first"
  p e.backtrace_locations[0]
  p e.backtrace_locations.equal?(e.backtrace_locations)
  old = e.backtrace_locations
  e.set_backtrace(old.drop(1).first(1))
  p e.backtrace_locations.map(&:lineno)
  p e.backtrace_locations.equal?(old)
end
