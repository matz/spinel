# A pattern that is neither a Regexp nor a String: its #to_str, or CRuby's
# TypeError. The call answered NoMethodError for the method itself.
require "strscan"

class Conv
  def to_str = "ab"
end

def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

def typed = StringScanner.new("ab cd")
def boxed = [StringScanner.new("ab cd"), 1].first

try { typed.scan(1) }
try { typed.scan(:ab) }
try { typed.scan(1.5) }
try { typed.scan(["ab"]) }
try { typed.scan(nil) }
try { typed.scan(true) }
try { typed.check(1) }
try { typed.skip(1) }
try { typed.match?(1) }
try { typed.exist?(1) }
try { typed.scan_until(1) }
try { typed.check_until(1) }
try { typed.skip_until(1) }
try { typed.scan_full(1, true, true) }
try { typed.search_full(1, true, true) }
try { typed.scan(Conv.new) }
try { typed.skip(Conv.new) }

try { boxed.scan(1) }
try { boxed.scan(:ab) }
try { boxed.scan(["ab"]) }
try { boxed.scan_until(2.5) }
try { boxed.skip(1) }
try { boxed.scan(Conv.new) }
try { boxed.scan("ab") }
try { boxed.scan(/a/) }

# the argument runs once, after the receiver
def arg(n)
  puts "arg"
  n
end

try { typed.scan(arg(1)) }
try { boxed.scan(arg(1)) }

# the scanner stays where it was
s = typed
s.scan(/a/)
try { s.scan(1) }
p s.pos
p s.scan("b")
