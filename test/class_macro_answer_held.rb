# An Array a class macro answers is the same object where a lambda of the
# macro's, which a method it defines calls, holds it too
class Held
  def self.make
    names = [:x]
    c = -> { names }
    define_method(:get) { c.call }
    names
  end
  RESULT = make
end
Held::RESULT << :y
p Held::RESULT.equal?(Held.new.get), Held.new.get

class HeldLocal
  def self.make
    names = [:x]
    c = -> { names }
    define_method(:get) { c.call }
    names
  end
  r = make
  r << :y
end
p HeldLocal.new.get

# the Array it answers, printed on the way, is the caller's own
class Printed
  def self.names(*list)
    puts "names: #{list}"
    p list
    list.each { |n| define_method(n) { n } }
    list
  end
  made = names(:a, :b)
  made << :more
  p made
  LIST = names(:c)
  LIST << :other
end
p Printed::LIST, Printed.new.a, Printed.new.c

# one that an argument of a puts stores, or that a lambda made in the macro
# reads later, is the same object too
class Saved
  def self.make
    names = [:x]
    puts(($saved = names).size)
    define_method(:get) { :ok }
    names
  end
  def self.later
    names = [:x]
    $later = -> { "#{names}" }
    define_method(:also) { :ok }
    names
  end
  RESULT = make
  LATER = later
end
Saved::RESULT << :y
Saved::LATER << :z
p Saved::RESULT.equal?($saved), $saved, $later.call
