# A splat and written keywords, `x.m(*a, k: v)`, reach a builtin value's own
# method where a class of the program defines the name with a rest parameter.
require "stringio"

class Src
  def round(*a, **k) = [:round, a, k]
  def gets(*a, chomp: false) = [:gets, a, chomp]
  def readlines(*a, **k) = [:readlines, a, k]
  def lines(*a, **k) = [:lines, a, k]
  def first(*a, **k) = [:first, a, k]
end

def do_round(x, *a) = x.round(*a, half: :even)
def do_round_by(x, how, *a) = x.round(*a, half: how)
def do_gets(io, *a) = io.gets(*a, chomp: true)
def do_readlines(io, *a) = io.readlines(*a, chomp: true)
def do_lines(s, *a) = s.lines(*a, chomp: true)

def try
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

[Src.new, 2.5, 25, 3r / 2].each do |x|
  try { do_round(x) }
  try { do_round(x, 1) }
  try { do_round(x, -1) }
  try { do_round_by(x, :up) }
  try { do_round_by(x, nil, 1) }
end
try { do_round(2.5, 1, 2) }
try { do_round("s") }
try { do_round(nil, 1) }

[Src.new, StringIO.new("a\nb-c\n")].each do |io|
  try { do_gets(io) }
  try { do_gets(io, "-") }
  try { do_gets(io) }
  try { do_gets(io) }
end
[Src.new, StringIO.new("a\nb\n")].each { |io| try { do_readlines(io) } }
[Src.new, StringIO.new("a-b\n")].each { |io| try { do_readlines(io, "-") } }
[Src.new, "a\nb\n"].each { |s| try { do_lines(s) } }

# the keyword's value runs once, after the splat
def note(x) = (puts "note #{x.inspect}"; x)
def ordered(x, *a) = x.round(*note(a), half: note(:down))
[Src.new, 2.5].each { |x| try { ordered(x) } }
[Src.new, 2.25].each { |x| try { ordered(x, 1) } }

# an argument ahead of the splat, and keywords given as a Hash
def do_gets_after(io, x, *a) = io.gets(x, *a, chomp: true)
def do_gets_hash(io, h, *a) = io.gets(*a, **h)
[Src.new, StringIO.new("a-b-c")].each do |io|
  try { do_gets_after(io, "-") }
  try { do_gets_after(io, "-", 1) }
  try { do_gets_after(io, "-", 1, 2) } if StringIO === io
end
[Src.new, StringIO.new("a\nb\nc\n")].each do |io|
  try { do_gets_hash(io, { chomp: true }) }
  try { do_gets_hash(io, {}) }
  try { do_gets_hash(io, { chomp: true }, 1) }
end

# a builtin without keywords takes them as a Hash, one of its arguments
def do_first(x, *a) = x.first(*a, k: 1)
[Src.new, [1, 2]].each do |x|
  try { do_first(x) }
  try { do_first(x, 1) }
end

# with a block
def do_lines_each(s, *a) = s.lines(*a, chomp: true) { |l| puts "<#{l}>" }
[Src.new, "a\nb\n"].each { |s| try { do_lines_each(s) } }
