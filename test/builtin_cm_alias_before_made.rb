# A singleton alias of a builtin's class method, called from code that may
# run before the alias statement does: NoMethodError until it has run.
def try
  r = yield
  puts "ok #{r.class}"
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

def stamp_now = Time.stamp
def root_of(n) = Integer.root(n)
def nested(n) = Integer.root(Integer.root(n))
early = -> { Time.stamp }
blk = proc { Integer.root(81) }

try { stamp_now }
try { root_of(16) }
try { nested(16) }
try { early.call }
try { blk.call }

class << Time
  alias stamp now
end
class Integer
  class << self
    alias_method :root, :sqrt
  end
end

try { stamp_now }
p root_of(16)
p nested(16)
try { early.call }
p blk.call
p Integer.root(25)

# an alias a condition makes, and one a loop makes
def at_of(t) = Time.moment(t)
def never_of(t) = Time.never(t)
$made = ARGV.empty?
try { at_of(0) }
if $made
  class << Time
    alias moment at
  end
else
  class << Time
    alias never at
  end
end
try { at_of(0) }
try { never_of(0) }
def gm_of = Time.zulu(2000)
2.times do |i|
  try { gm_of }
  class << Time
    alias zulu gm
  end
end
# on the alias's line
def hold = Integer.isqrt(49)
r = []
r << (begin; hold; rescue NoMethodError; :none; end); class << Integer; alias isqrt sqrt; end; r << hold
p r
# from a class method of the class, by a bare name
class Integer
  def self.twice_root(n) = root(root(n))
  def self.self_root(n) = self.root(n)
  def self.late_root(n) = cube_root(n)
end
p Integer.twice_root(81)
p Integer.self_root(36)
try { Integer.late_root(27) }
class << Integer
  alias cube_root sqrt
end
p Integer.late_root(27)
