# A class's own full_message or detailed_message, called on an exception
# whose class only the run knows.
class Full < StandardError
  def full_message(highlight: false, **opts) = "full #{highlight} #{opts} #{message}"
end

class FullSub < Full; end

class FullSuper < Full
  def full_message(**) = "sub of #{super}"
end

module Told
  def detailed_message(highlight: false, **) = "told #{highlight} #{message}"
end

class Detail < StandardError
  include Told
end

class Wrap < StandardError
  def detailed_message(**kw) = "[#{super(**kw)}]"
end

class Odd < StandardError
  def full_message(**) = nil
  def detailed_message(**) = [1]
end

class Hidden < StandardError
  private def full_message(**) = "hidden"
end

def caught(k)
  raise k, "m" if k
rescue => e
  e
end

def arg(v)
  puts "arg"
  v
end

[Full, FullSub, FullSuper, Odd].each do |k|
  begin
    raise k, "a"
  rescue => e
    p e.full_message
    p e.full_message(highlight: true, order: :top)
  end
end

[Detail, Wrap, Odd, RuntimeError].each do |k|
  begin
    raise k, "b"
  rescue => e
    p e.detailed_message
    p e.detailed_message(highlight: false)
  end
end

begin
  raise "c"
rescue => e
  puts e.full_message(highlight: false)
end

begin
  raise Full, "d"
rescue
  p $!.full_message, $!.public_send(:full_message), $!.method(:full_message).call
end

begin
  raise Hidden, "e"
rescue => e
  begin
    p e.full_message
  rescue NoMethodError => n
    p n.name
  end
end

opts = { highlight: true }
e = caught(Full)
p e.full_message(**opts)
puts e&.full_message(highlight: arg(false))
s = e.full_message
s << "!"
puts s
p caught(nil)&.full_message(highlight: arg(true))
puts caught(Detail).detailed_message(highlight: arg(true))
