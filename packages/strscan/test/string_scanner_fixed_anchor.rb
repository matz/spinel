# StringScanner.new(str, fixed_anchor: true): the keyword (or the optional
# argument's Hash) sets the mode, an unknown key or a third argument is
# ArgumentError, and in the mode ^, \A and a lookbehind read the whole
# string rather than the rest.
require "strscan"

def try
  yield
rescue ArgumentError => e
  p [e.class, e.message]
end

# the keyword's value: truthy or not
p StringScanner.new("a", fixed_anchor: true).fixed_anchor?
p StringScanner.new("a", fixed_anchor: false).fixed_anchor?
p StringScanner.new("a", fixed_anchor: nil).fixed_anchor?
p StringScanner.new("a", fixed_anchor: 0).fixed_anchor?
p StringScanner.new("a").fixed_anchor?
p StringScanner.new("a", true).fixed_anchor?
try { StringScanner.new("a", "dup", fixed_anchor: true) }
p StringScanner.new("a", { fixed_anchor: true }).fixed_anchor?
p StringScanner.new("a", {}).fixed_anchor?
try { StringScanner.new("a", { "x" => 1, foo: 2 }) }
flag = [true, false][1]
p StringScanner.new("a", fixed_anchor: flag).fixed_anchor?
opts = { fixed_anchor: true }
p StringScanner.new("a", **opts).fixed_anchor?

# keywords it does not take, and counts it does not take
try { StringScanner.new("a", foo: 1) }
try { StringScanner.new("a", foo: 1, bar: 2) }
try { StringScanner.new("a", fixed_anchor: true, foo: 1) }
try { StringScanner.new("a", 1, 2) }
try { StringScanner.new("a", 1, 2, fixed_anchor: true) }
bad = { baz: 1 }
try { StringScanner.new("a", **bad) }

# a keyword's value is any expression
s = StringScanner.new("x\ny", fixed_anchor: [1].include?(1))
p s.fixed_anchor?

# ^ and \A keep the string's positions after a scan
s = StringScanner.new("ab\ncd", fixed_anchor: true)
p s.scan(/a/)
p s.scan(/^b/)
p s.scan(/\Ab/)
p s.scan(/b/)
p s.scan(/\n/)
p s.scan(/^c/)
p s.pos
s.reset
p s.scan(/\Aab/)
p s.pre_match
p s.post_match
s.pos = 1
p s.scan(/(?<=a)b/)
p s[0]

# the forward searches
s = StringScanner.new("xab\nab", fixed_anchor: true)
s.pos = 1
p s.scan_until(/^a/)
p s.pos
p s.pre_match
p s.matched
s.pos = 1
p s.check_until(/\Ax/)
p s.exist?(/^ab/)
p s.skip_until(/^ab/)
p s.pos

# match?, skip, check
s = StringScanner.new("ab", fixed_anchor: true)
s.pos = 1
p s.match?(/^b/)
p s.skip(/^b/)
p s.check(/^b/)
p s.match?(/b/)
p s.skip(/b/)

# the default re-anchors at the pointer
t = StringScanner.new("ab\ncd")
t.pos = 1
p t.scan(/^b/)
p t.scan(/(?<=a)/)

# string=, reset and terminate keep the flag; dup and clone do not
u = StringScanner.new("ab", fixed_anchor: true)
u.pos = 1
d = u.dup
p d.fixed_anchor?
p d.scan(/^b/)
u.string = "cd"
p u.fixed_anchor?
u.pos = 1
p u.scan(/\Ad/)
p u.scan(/d/)
p u.clone.fixed_anchor?
u.reset
u.terminate
p u.fixed_anchor?
