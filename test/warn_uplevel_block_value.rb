# A block's last call that a warn(uplevel:) counts its frames past is the
# value the yield answers, not a statement run for its effect.
$stderr = $stdout

class Reading
  attr_reader :at
  def initialize(at) = @at = at
  def self.checked(at)
    warn("checked is deprecated", uplevel: 2)
    at
  end
  def moved(by) = Reading.new(Reading.checked(@at) + by)
  def text(by) = "#{Reading.checked(@at)}+#{by}"
  def list(by) = [Reading.checked(@at), by]
  def maybe(by) = Reading.checked(@at) > 3 ? @at : nil
  def inspect = "#<Reading #{@at}>"
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def plain
  v = yield
  p v
  v
end

def keep(n)
  @kept = yield n
end

r = Reading.new(3)
[1, 2].each do |by|
  try("moved #{by}") { r.moved(by) }
end
try("raises") { r.moved("x") }
plain { r.moved(10) }
plain { a = 1; r.moved(a) }
p keep(5) { |n| r.moved(n) }.at

def text_of
  s = yield
  puts s.upcase
end
text_of { r.text(4) }

def list_of
  s = yield
  p s.size
end
list_of { r.list(4) }

def maybe_of
  s = yield
  p s
end
maybe_of { r.maybe(1) }
maybe_of { Reading.new(9).maybe(1) }

def any_of
  s = yield
  p s
end
any_of { r.moved(1) }
any_of { r.text(1) }
any_of { 5 }
any_of { next 6 if r.at > 5; r.moved(2) }
