# A throw in the method an Enumerator walks reaches the catch around the
# walk, after the method's ensures: CRuby runs to_a, zip or map in the
# caller's fiber. #next has a fiber of its own, which a throw does not leave.
class Items
  include Enumerable

  def each
    yield 1
    yield 2
    throw :out, 9
  ensure
    puts "ensure"
  end
end

p catch(:out) { Items.new.to_enum.to_a }
p catch(:out) { Items.new.each_slice(2).to_a }
p catch(:out) { Items.new.each_slice(2).first(2) }
p catch(:out) { Items.new.enum_for(:each).each_with_index.map { |x, i| x + i } }
p catch(:out) { [5, 6, 7].zip(Items.new.to_enum) }
p catch(:out) { Items.new.lazy.map { |x| x * 2 }.to_a }
p catch(:out) { Items.new.to_enum.first(2) }

# next and peek
e = Items.new.to_enum
r = catch(:out) do
  p e.next, e.next
  begin
    e.next
  rescue UncaughtThrowError => x
    p x.message, x.tag, x.value
  end
  :done
end
p r

# the tag is an object, a String, nil
class Tagged
  include Enumerable

  def initialize(tag) = @tag = tag

  def each
    yield 1
    throw @tag, [1, "two"]
  end
end
o = Object.new
p catch(o) { Tagged.new(o).each_slice(2).to_a }
s = "tag".dup
p catch(s) { Tagged.new(s).each_slice(2).to_a }
p((catch("tag".dup) { Tagged.new(s).each_slice(2).to_a } rescue $!.class))
p catch(nil) { Tagged.new(nil).each_slice(2).to_a }

# the innermost catch of the tag takes it, and one inside the walk first
r = catch(:out) do
  p catch(:out) { Items.new.each_slice(2).to_a }
  :outer
end
p r

class Inner
  include Enumerable

  def each
    yield catch(:out) { throw :out, 3 }
    yield 4
  end
end
p catch(:out) { Inner.new.each_slice(1).to_a }

# a walk in a walk
class Outer
  include Enumerable

  def each
    Items.new.each_slice(1).to_a.each { |x| yield x }
  ensure
    puts "outer ensure"
  end
end
p catch(:out) { Outer.new.each_slice(2).to_a }

# an ensure that yields, raises, or throws elsewhere
class Ensures
  include Enumerable

  def initialize(way) = @way = way

  def each
    yield 1
    throw :out, "thrown"
  ensure
    case @way
    when :yield then yield 2
    when :raise then raise "from ensure"
    when :throw then throw :other, "other"
    end
  end
end
p catch(:out) { Ensures.new(:yield).each_slice(1).to_a }
p((catch(:out) { Ensures.new(:raise).each_slice(1).to_a } rescue $!.message))
p catch(:other) { catch(:out) { Ensures.new(:throw).each_slice(1).to_a } }

# an ensure whose own throw a return cancels
class Cancels
  include Enumerable

  def each
    yield 1
    throw :out, "first"
  ensure
    cancelled
  end

  def cancelled
    throw :other, "second"
  ensure
    return
  end
end
p catch(:other) { [:out, catch(:out) { Cancels.new.each_slice(1).to_a }] }

# the walk in a Fiber and in a Thread: the throw stops at their catch
f = Fiber.new { catch(:out) { Items.new.each_slice(2).to_a } }
p f.resume
p Thread.new { catch(:out) { Items.new.each_slice(2).to_a } }.value
r = catch(:out) do
  g = Fiber.new { Items.new.each_slice(2).to_a }
  begin
    g.resume
  rescue UncaughtThrowError => x
    x.message
  end
end
p r

# many, each leaving a fiber
n = 0
300.times { |i| n += catch(:out) { Tagged.new(:out).each_slice(2).to_a }.size }
p n
