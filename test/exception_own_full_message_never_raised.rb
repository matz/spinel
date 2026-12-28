# An exception class that is never raised defines the method: the runtime's
# text reaches uses that take the String itself and uses that read its bytes.
class Full < StandardError
  def full_message(**) = +"own"
end

class Detail < StandardError
  def detailed_message(**) = "own"
end

class Other < StandardError
  attr_reader :a
  def initialize(m)
    super
    @a = 1
  end
end

class RangeError
  def full_message(**) = "reopened"
  def detailed_message(**) = "reopened"
end

def caught(k)
  raise k, "m"
rescue => e
  e
end

def full0(e) = e.full_message(highlight: false)

def full1(e) = e.full_message

def detail0(e) = e.detailed_message

def detail1(e) = e.detailed_message(highlight: false)

begin
  raise "m"
rescue => e
  p e.detailed_message
  puts "<#{e.detailed_message}>", e.detailed_message + "x", e.detailed_message.upcase
  s = e.detailed_message
  s << "!"
  puts s
  p [e.detailed_message, 1], $!.detailed_message == "", e&.detailed_message.size
  p e.detailed_message(highlight: false)
  puts "<#{e.detailed_message(highlight: false)}>", e.detailed_message(highlight: false) + "x", e.detailed_message(highlight: false).upcase
  s = e.detailed_message(highlight: false)
  s << "!"
  puts s
  p [e.detailed_message(highlight: false), 1], $!.detailed_message(highlight: false) == "", e&.detailed_message(highlight: false).size
  p e.full_message(highlight: false)
  puts "<#{e.full_message(highlight: false)}>", e.full_message(highlight: false) + "x", e.full_message(highlight: false).upcase
  s = e.full_message(highlight: false)
  s << "!"
  puts s
  p [e.full_message(highlight: false), 1], $!.full_message(highlight: false) == "", e&.full_message(highlight: false).size
  p e.full_message.include?("RuntimeError"), full1(e).size > 5
  t = e.full_message
  t << "!"
  p t[-1], [e.full_message].size
  p full0(e), detail0(e), detail1(e)
end

begin
  raise Other, "o"
rescue Other => e
  p e.detailed_message, e.full_message(highlight: false)
  s = e.detailed_message(highlight: false)
  s << "!"
  puts s
end

p caught(RangeError).detailed_message, caught(RangeError).full_message
