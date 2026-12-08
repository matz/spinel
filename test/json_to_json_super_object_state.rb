# A to_json whose super is json's Object#to_json: the one argument is
# the State or the options the string is written under, the block
# argument and to_s run ahead of the count, and to_s must give a String.
require "json"

class A
  def to_s = "é /x"
  def to_json(*a) = super(*a)
end
class P
  def to_s = "é"
  def to_json(st = nil) = super
end
class Q
  def to_s = "é/"
  def to_json(st = nil) = super(st)
end
class R
  def to_s = "é"
  def to_json(*a) = super
end
class Z
  def to_s = "é"
  def to_json(*) = super()
end

st = JSON::State.new(ascii_only: true)
puts A.new.to_json
puts A.new.to_json(st)
puts A.new.to_json(JSON::State.new(script_safe: true))
puts A.new.to_json(ascii_only: true)
puts A.new.to_json({ script_safe: true })
puts A.new.to_json(nil)
puts A.new.to_json(5)
puts P.new.to_json, P.new.to_json(st)
puts Q.new.to_json, Q.new.to_json(st), Q.new.to_json({ ascii_only: true })
puts R.new.to_json(st), Z.new.to_json(st)
puts JSON.generate([A.new, P.new, Q.new, R.new, Z.new], ascii_only: true)
puts JSON.generate([A.new, P.new, Q.new, R.new, Z.new], script_safe: true)
puts JSON.generate([A.new, P.new, Q.new, R.new, Z.new])
puts JSON.generate(A.new, ascii_only: true)
puts JSON.pretty_generate({ "k" => R.new })
puts JSON.dump([R.new])

# a subclass of JSON::State
class MyState < JSON::State; end
puts Q.new.to_json(MyState.new(ascii_only: true)), A.new.to_json(MyState.new(script_safe: true))
puts R.new.to_json(MyState.new)

# the block argument and to_s run, then the count is checked
$log = []
def blk = ($log << :blk; proc { })
class B
  def to_s = ($log << :to_s; "b")
  def to_json(*a) = super(*a, &blk)
end
class C
  def to_s = ($log << :to_s; "c")
  def to_json(*a) = super
end
[B, C].each do |k|
  begin
    k.new.to_json(1, 2)
  rescue ArgumentError => e
    puts e.message
  end
  p $log
  $log.clear
  puts k.new.to_json
  p $log
  $log.clear
end

# a to_s that gives no String
class D
  def initialize(v) = @v = v
  def to_s = @v
  def to_json(*) = super
end
[42, nil, :sym, [1], "ok"].each do |v|
  begin
    puts D.new(v).to_json
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end

# options of the layout, the depth and the keys change nothing for the String
def opt(o)
  puts Q.new.to_json(o)
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
opt({ indent: "  " })
opt({ indent: "  ", space: " ", space_before: " ", object_nl: "\n", array_nl: "\n" })
opt({ indent: "\t", ascii_only: true })
opt({ object_nl: "\n", script_safe: true })
opt({ indent: nil, space: false, array_nl: "" })
opt({ indent: 5 })
opt({ space: :x })
opt({ strict: true })
opt({ as_json: ->(x) { 1 } })
opt({ as_json: 5 })
opt({ as_json: :itself })
opt({ as_json: :no_such_method, ascii_only: true })
opt({ as_json: true })
opt({ as_json: "x" })
opt({ as_json: { a: 1 } })
opt({ as_json: { "k" => 2 }, script_safe: true })
opt({ as_json: {} })
opt({ as_json: false })
opt({ as_json: nil, depth: 3, allow_duplicate_key: false })
opt({ allow_nan: true, max_nesting: 0 })
opt({ buffer_initial_length: 5, sort_keys: true })
opt({ "indent" => "  " })
opt(JSON::State.new(indent: "  ", ascii_only: true))
