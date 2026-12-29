# A method of Exception's own that a later body of an exception class defines
# or undefines: a call that runs ahead of that body finds Exception's, one
# after it finds what the body leaves.
def try
  p yield
rescue NameError => e
  puts e.class, e.message
end

class Plain < StandardError; end

class Shown < StandardError
  def bare = inspect
  def own = self.inspect
  def why = cause
  def place = self.backtrace
  def long = detailed_message
  def twin = exception.equal?(self)
end
class ShownBelow < Shown; end

def shown_all
  [Shown.new("ab"), ShownBelow.new("cd")].each do |e|
    try { e.bare }
    try { e.own }
    try { e.why }
    try { e.place }
    try { e.long }
    try { e.twin }
  end
  [Shown, Plain].each do |k|
    e = k.new("ef")
    try { e.inspect }
    try { e.backtrace }
    try { e.cause }
    try { e.detailed_message }
  end
end
shown_all
try { Shown.new("gh").inspect }
class Shown
  def inspect = "shown"
  def cause = :none
  def backtrace = ["here"]
  def detailed_message(highlight: false) = "at length"
  def exception(*) = self
end
shown_all
try { Shown.new("gh").inspect }

class Gone < StandardError
  def bare = message
  def own = self.message
  def look = inspect
  def why = cause
end
class GoneBelow < Gone; end

def gone_all
  [Gone, GoneBelow].each do |k|
    e = k.new("ab")
    try { e.bare }
    try { e.own }
    try { e.message }
    try { e.look }
    try { e.why }
    try { e.set_backtrace(["a"]) }
    try { e.to_s }
  end
end
gone_all
try { Gone.new("cd").message }
try { GoneBelow.new("cd").backtrace }
class Gone
  undef_method :message
  undef_method :inspect, :cause
  undef backtrace, set_backtrace
end
gone_all
try { Gone.new("cd").message }
try { GoneBelow.new("cd").backtrace }
class GoneBelow
  def message = "back"
end
gone_all
