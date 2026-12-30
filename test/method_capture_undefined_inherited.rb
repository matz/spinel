# spinel: share
# x.method(:name) raises NameError where x's class undefines the method it
# inherits, with undef or undef_method: making the Method raises, whether or not
# the program calls it. After remove_method the lookup goes on above the class.
class Stone
  def zap = :stone_zap
  def zip = :stone_zip
  def zup = :stone_zup
end
class Pebble < Stone
  undef zap
  undef_method :zip
end
class Grain < Pebble
  def zip = :grain_zip
end
class Sand < Stone
  def zup = :sand_zup
  remove_method :zup
end

class Failure < StandardError
  def zap = :failure_zap
  def zip = :failure_zip
  def zup = :failure_zup
end
class Undone < Failure
  undef zap
  undef_method :zip
end
class Below < Undone
  def zip = :below_zip
end
class Removed < Failure
  def zup = :removed_zup
  remove_method :zup
end

def try
  yield.inspect
rescue NameError => n
  "#{n.class}: #{n.message}"
end

# making the Method, then calling it too
def named(x) = [try { x.method(:zap).name }, try { x.method(:zip).name }, try { x.method(:zup).name }]
def called(x) = [try { x.method(:zap).call }, try { x.method(:zip).call }, try { x.method(:zup).call }]

[Stone, Pebble, Grain, Sand, Failure, Undone, Below, Removed].each do |k|
  puts "#{k}:", named(k.new), called(k.new)
end

# where only exceptions, or only other objects, reach the capture
def error_zap(e) = try { e.method(:zap).unbind.name }
def stone_zap(s) = try { s.method(:zap).unbind.name }
puts error_zap(Failure.new("m")), error_zap(Undone.new("m")), error_zap(Below.new("m"))
puts stone_zap(Stone.new), stone_zap(Pebble.new), stone_zap(Grain.new)
