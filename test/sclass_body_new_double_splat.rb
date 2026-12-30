# Double-splat operands in singleton-class `new` calls convert via `to_hash`
# at their original operand position, before block conversion and the guard.

class KW
  def initialize(label, h)
    @label = label
    @h = h
  end

  def to_hash
    puts "#{@label}#to_hash"
    @h
  end
end

class BadKW
  def to_hash
    puts "BadKW#to_hash"
    raise "bad_kw" if ARGV.empty?
    {}
  end
end

class BL
  def initialize(label, val = :blk)
    @label = label
    @val = val
  end

  def to_proc
    puts "#{@label}#to_proc"
    v = @val
    -> { v }
  end
end

class A; end
begin
  class << A
    new(**KW.new("A", {}), &BL.new("A"))
  end
rescue TypeError
  puts "A:TypeError"
end

begin
  class << A
    new(**BadKW.new, &BL.new("Bad"))
  end
rescue RuntimeError => e
  puts "Bad:#{e.message}"
end

class B; end
class << B
  def self.new(a: 0, &b) = [a, b.call] if ARGV.empty?
end
class << B
  p new(**KW.new("B", { a: 7 }), &BL.new("B", :ok))
end

# Deferred `class << T; new; end` with an inherited Base::T and a later
# lexical Sub::T still raises TypeError when called after Sub::T is defined.
class Base
  class T; end
end
class Sub < Base
  def self.run
    class << T
      new
    end
  end
  class T; end
  class << Base::T
    def self.new = :base_t
  end
  p((run rescue :type_err))
end
