# Exception#full_message shows what a program's own detailed_message answers,
# handing it highlight: and the other keywords it was given.
class Own < StandardError
  def detailed_message(highlight: false, **opts) = "own #{highlight.inspect} #{opts.inspect}"
end
class Sub < Own; end
class Plain < StandardError; end
class NilText < StandardError
  def detailed_message(**) = nil
end
class EmptyText < StandardError
  def detailed_message(**) = ""
end
class SymText < StandardError
  def detailed_message(**) = :sym
end
class TwoLines < StandardError
  def detailed_message(**) = "one\ntwo\n"
end
class Hidden < StandardError
  private def detailed_message(**) = "private"
end
class Made < StandardError
  define_method(:detailed_message) { |highlight:, **| "made #{highlight}" }
end
class Counted < StandardError
  def message
    puts "message asked"
    "m"
  end
  def detailed_message(**) = "not asked"
end
module Shown
  def detailed_message(**) = "module's"
end
class Mixed < StandardError
  include Shown
end

def tail(text) = text.sub(/\A.*?: /, "")

puts tail(Own.new("m").full_message(highlight: false))
puts tail(Own.new("m").full_message(highlight: true))
puts tail(Sub.new("m").full_message(highlight: false, order: :top))
puts tail(Own.new("m").full_message(foo: 1, highlight: nil)).sub("true", "false")
puts tail(Plain.new("m").full_message(highlight: false))
puts tail(NilText.new("m").full_message(highlight: false))
p tail(NilText.new("m").full_message(highlight: true))
puts tail(EmptyText.new("m").full_message(highlight: false))
puts tail(SymText.new("m").full_message(highlight: false))
p tail(TwoLines.new("m").full_message(highlight: false))
puts tail(Hidden.new("m").full_message(highlight: false))
puts tail(Made.new("m").full_message(highlight: false))
puts tail(Counted.new.full_message(highlight: false))
puts tail(Mixed.new("m").full_message(highlight: false))

# a receiver of more than one class
[Own.new("a"), Plain.new("b"), KeyError.new("k")].each do |x|
  puts tail(x.full_message(highlight: false))
  puts tail(x.full_message(highlight: false, order: :top))
end
begin
  [Own.new("a"), 1].last.full_message(highlight: false)
rescue NoMethodError => e
  puts e.message
end
begin
  [Own.new("a"), 1].first.full_message(highlight: 3)
rescue ArgumentError => e
  puts e.message
end

# the causes too
begin
  begin
    raise Own, "inner"
  rescue
    raise Plain, "outer"
  end
rescue => e
  puts e.full_message(highlight: false).lines.map { |l| tail(l) }
  puts e.full_message(highlight: false, order: :bottom).lines.map { |l| tail(l) }
end

# an error the method raises is the caller's
class Fails < StandardError
  def detailed_message(**) = raise("inside")
end
begin
  Fails.new("m").full_message(highlight: false)
rescue => e
  puts e.message
end
