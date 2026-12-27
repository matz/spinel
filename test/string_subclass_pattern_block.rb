# A String subclass's instance, or an object with a to_str, as the pattern
# of the forms with a block, a Hash or no replacement at all.
class Sep < String; end
class Conv
  def to_str
    puts "to_str"
    "b"
  end
end
s = Sep.new("b")
c = Conv.new
str = "abcb"
mixed = [+"abcb", 1]

def try
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

[1, 2].each do |i|
  try { str.gsub(s) { |m| m.upcase * i } }
end
try { str.sub(s) { |m| m.upcase } }
try { str.gsub(s) { 2 } }
try { str.gsub(s) { $~.pre_match } }
try { str.gsub(c) { |m| m.upcase } }
try { "a.b".gsub(Sep.new(".")) { "-" } }
try { str.gsub(Sep.new("")) { "-" } }
try { x = +"abcb"; x.gsub!(s) { |m| m.upcase }; x }
try { x = +"abcb"; x.sub!(s) { |m| m.upcase }; x }
try { x = +"abcb"; x.gsub!(Sep.new("z")) { |m| m.upcase } }
try { "abcb".freeze.gsub!(s) { "x" } }

hash = { "b" => "X" }
try { str.gsub(s, hash) }
try { str.sub(s, hash) }
try { str.gsub(c, hash) }
try { str.gsub(s, "b" => 1) }
try { str.gsub(s, Hash.new { |_, k| k * 2 }) }
try { x = +"abcb"; x.gsub!(s, hash); x }
try { "a.b".gsub(Sep.new("."), "." => "-") }

try { a = []; str.scan(s) { |m| a << m }; a }
try { a = []; str.scan(s) { a << $~.pre_match }; a }
try { a = []; str.scan(c) { |m| a << m }; a }

try { str.gsub(s).to_a }
try { str.gsub(c).to_a }
try { str.gsub(s).with_index { |m, i| m + i.to_s } }

try { mixed[0].gsub(s) { |m| m.upcase } }
try { mixed[0].gsub(s, hash) }
try { mixed[0].gsub(s, "z") }
try { mixed[0].sub(c, "z") }
try { mixed[1].gsub(s, "z") }
try { str.gsub(Object.new) { "x" }.size }

# a to_str that substitutes is no match of the call's own
class Subs
  def to_str = "zb".sub("z", "")
end
u = Subs.new
try { (+"xyz").gsub!(u, "r") }
try { (+"xyz").sub!(u, "y" => "r") }
try { (+"xyz").gsub!(u) { "r" } }
try { (+"xyz").gsub!([u, 1][0], "r") }
try { (+"abc").gsub!(u, "r") }

# the conversion runs ahead of the read of the receiver
class Mut
  def initialize(s) = @s = s
  def to_str
    @s.replace("xbyb")
    "b"
  end
end
try { x = +"abcb"; a = []; x.scan(Mut.new(x)) { |m| a << m << $~.pre_match }; a }
try { x = +"abcb"; x.gsub(Mut.new(x)) { |m| m.upcase } }

# an Enumerator converts when it is walked
[str.gsub(c), str.gsub([c, 1][0])].each do |e|
  puts "made"
  try { e.to_a }
  try { e.first }
  try { e.next }
  try { e.with_index { |m, i| m + i.to_s } }
  try { e.each { |m| m.upcase } }
  try { e.map { |m| m.upcase } }
  try { e.size }
end
