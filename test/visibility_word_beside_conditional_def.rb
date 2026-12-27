# A visibility word that stands under the condition its def stands under
# (`if c; def m; end; private :m; end`) edits the def that branch made,
# and no other branch's.
def t
  p yield
rescue NoMethodError => e
  puts e.message
end

class C1
unless ARGV.any?
  private def marks1 = 1
  public :marks1
end
end
t { C1.new.marks1 }

class C2
unless ARGV.any?
  public def marks2 = 1
  private :marks2
end
end
t { C2.new.marks2 }

class C3
unless ARGV.any?
  private
  def marks3 = 1
  public :marks3
end
end
t { C3.new.marks3 }

class C4
if ARGV.empty?
  def marks4 = 1
  private :marks4
else
  def marks4 = 2
  private :marks4
end
end
t { C4.new.marks4 }

class C5
if ARGV.empty?
  def marks5 = 1
  private :marks5 if $0
end
end
t { C5.new.marks5 }

class C6
if ARGV.empty?
  private def marks6 = 1
  protected :marks6
else
  def marks6 = 2
  protected :marks6
end
end
t { C6.new.marks6 }

class C7
if ARGV.any?
  def marks7 = 1
 private :marks7
else
  def marks7 = 2
  protected :marks7 if $0
end
end
t { C7.new.marks7 }

module M2
  if ARGV.empty?
    def twice(&b) = b.call(2)
    private :twice
  else
    def twice(&b) = b.call(3)
    private :twice
  end
  def n = twice { |v| v * 2 }
end
class A2; include M2; end
t { A2.new.n }; t { A2.new.twice { 1 } }; t { A2.new.method(:twice).call { |v| v } }

class A3
  if ARGV.empty?
    def ==(o) = other(o)
    def other(o) = o.val == val
    def val = 3
    protected :val, :other
  end
  def initialize; end
end
t { A3.new == A3.new }; t { A3.new.val }; t { A3.new.other(A3.new) }

class A6
  class << self
    if ARGV.empty?
      def hidden = 1
      private :hidden
      def n = hidden
    end
  end
end
t { A6.hidden }; t { A6.n }

class Open
  if ARGV.empty?
    def level(x = 1) = x + 1
    private :level
  end
end
class Opened < Open
  def ask = level
  public :level
end
t { Opened.new.level }
t { Opened.new.ask }
t { Open.new.level }
