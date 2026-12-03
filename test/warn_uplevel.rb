# warn(..., uplevel: n) with n >= 1 prefixes the first line with the
# location of the frame n levels above the warn: the call of a deprecated
# method, or of the method that called it. Rack warns this way about an
# obsolete status symbol and a deprecated method.
def old = warn("old is deprecated", uplevel: 1)
old
old

def old_value(x)
  warn("old_value is deprecated", "use new_value", uplevel: 1)
  x * 2
end
p old_value(3)
p [1, 2].map { |i| old_value(i) }
2.times do
  old
end

def helper
  old
  old_value(5) + 1
end
p helper

def deep = warn("deep is deprecated", uplevel: 2)
def middle
  deep
end
middle

def far = warn("far", uplevel: 3)
far
warn("top", uplevel: 1)

class Legacy
  def self.make = warn("Legacy.make is deprecated", uplevel: 1)
  def run(n)
    warn("Legacy#run is deprecated", uplevel: 1)
    n + 1
  end
end
Legacy.make
p Legacy.new.run(1)

def count_down(n)
  warn("count_down #{n}", uplevel: 1) if n == 0
  count_down(n - 1) if n > 0
end
count_down(2)
p old_value(old_value(1))

# A warn in a block given to a builtin iterator: CRuby counts the block's
# frame and the iterator's, both at the line of the iterator's call. Rack's
# Utils.status_code warns this way, from a Hash#fetch block, uplevel: 3,
# in a program whose Headers class (a Hash) defines its own fetch.
class Headers < Hash
  def fetch(key, *rest, &block) = super(key.downcase, *rest, &block)
end
h = Headers.new
h["a"] = 1
p h.fetch("A")
module Codes
  OK = { ok: 200 }
  OLD = { gone_away: 410 }
  def self.status_code(status)
    OK.fetch(status) do
      code = OLD.fetch(status) { raise ArgumentError, "bad" }
      warn "Status code #{status.inspect} is deprecated", uplevel: 3
      code
    end
  end
end
class Resp
  def initialize(s) = @status = Codes.status_code(s)
  attr_reader :status
end
p Resp.new(:gone_away).status

def in_blocks
  [1].each { warn("b1", uplevel: 1); warn("b2", uplevel: 2); warn("b3", uplevel: 3) }
  2.times { |i| [5].map { warn("n#{i}", uplevel: 4) } }
end
in_blocks
[1].each { warn("top block", uplevel: 3) }

# a call whose argument raises leaves no record for a later call
def boom = raise("boom")
begin
  old_value(boom)
rescue RuntimeError
end
old

# a `for` body runs as a block given to each; a level past any stack
def via_for
  for i in [1]
    warn("for body", uplevel: 2)
  end
end
via_for
def very_far = warn("very far", uplevel: 1_000_000)
very_far

# an empty Array message writes the prefix alone, with no newline
def empty_list = warn([], uplevel: 1)
empty_list
warn("after", uplevel: 0)
