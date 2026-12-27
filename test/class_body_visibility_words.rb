# A bare visibility word in a class body, under a condition or sent: the defs after it take the visibility the word
# has where it runs, whichever branch is written last.
EV = 5
MODE = "dev"
QUIET = false

def try(o, m, *a) = (o.public_send(m, *a) rescue "#{$!.class}: #{$!.message}")
def lists(k) = [k.private_instance_methods(false), k.protected_instance_methods(false), k.public_instance_methods(false)].map(&:sort).inspect

# conditions fixed by literals and constants
class Fixed
  EV == 5 ? private : public
  def tern = 1
  public
  if EV != 5
    private
  elsif MODE == "dev"
    protected
  else
    public
  end
  def chain = 2
  public
  private if false
  def off = 3
  private unless !QUIET
  def off2 = 4
  EV > 5 and private
  def off3 = 5
  private if EV == 5 && !QUIET
  def on = 6
end
%i[tern chain off off2 off3 on].each { |m| puts "#{m}: #{try(Fixed.new, m)}" }
puts lists(Fixed)

# words that are sent
class Sent
  send(:private)
  def a = 1
  self.send(:protected)
  def b = 2
  __send__("public")
  def c = [a, b]
  r = send(:private)
  p r
  def d = 4
end
%i[a b c d].each { |m| puts "#{m}: #{try(Sent.new, m)}" }
puts lists(Sent)
module Fn
  send(:module_function)
  def twice(x) = x * 2
end
puts Fn.twice(4)
class Mail   # (an instance method, which no class finds)
  def send(to) = "to #{to}"
end
puts Mail.new.send(:me)

# a class has no module_function: the word raises, and opens no section
class NoFn
  module_function if false
  def a = 1
  begin
    module_function
  rescue NameError => e
    puts e.message
  end
  def b = 2
  module_function unless ARGV.empty?
  def c = 3
end
puts NoFn.new.a, NoFn.new.b, NoFn.new.c
module ModFn
  module_function if QUIET
  def a = 1
end
puts ModFn.respond_to?(:a)

# conditions the run decides, each way
class RunYes
  def initialize = @w = 9
  private if ARGV.empty?
  attr_accessor :q
  attr_reader :w
  define_method(:dm) { |x| x + 1 }
  def m = 1
  alias m2 m
  public
  def use = (self.q = 5; [q, w, dm(1), m, m2])
end
class RunNo
  def initialize = @w = 9
  private unless ARGV.empty?
  attr_accessor :q
  attr_reader :w
  define_method(:dm) { |x| x + 1 }
  def m = 1
  alias m2 m
  public
  def use = (self.q = 5; [q, w, dm(1), m, m2])
end
[RunYes.new, RunNo.new].each do |o|
  puts o.use.inspect
  puts try(o, :q), try(o, :q=, 3), try(o, :w), try(o, :dm, 4), try(o, :m), try(o, :m2)
  puts o.respond_to?(:m), o.class.private_method_defined?(:m)
end
begin
  puts RunNo.new.m
  puts RunYes.new.m
rescue NoMethodError => e
  puts e.message
end
class RunArms
  ARGV.empty? ? private : public
  def a = 1
  case ARGV.size
  when 0 then protected
  else private
  end
  def b = 2
  begin
    raise "x" if ARGV.empty?
    public
  rescue RuntimeError
    private
  end
  def c = 3
  if ARGV.empty? then public else private end
  def all(o) = [a, o.b, c]
end
o = RunArms.new
puts try(o, :a), try(o, :b), try(o, :c), o.all(o).inspect

# in a singleton class, a module and a class builder's block
class Single
  class << self
    EV == 5 ? private : public
    def hidden = 1
    public if ARGV.empty?
    def shown = hidden
  end
end
puts Single.shown
begin
  Single.hidden
rescue NoMethodError => e
  puts e.message
end
module Mix
  private if ARGV.empty?
  def inner = 7
  send(:public)
  def outer = inner
end
Built = Class.new do
  include Mix
  EV == 6 ? public : private
  def z = 1
end
puts try(Built.new, :inner), try(Built.new, :outer), try(Built.new, :z)

# a second definition of the method after the word: in the same body, in a later one, an attribute, an alias
class Second
  protected if ARGV.empty?
  def two = 0
  def two = 1
  def att = 2
  attr_accessor :att
  def src = 3
  def ali = 4
  alias ali src
  def peer(o) = [o.two, o.att, o.ali]
end
class Later
  def two = 0
  def three = 5
end
class Later
  protected if ARGV.empty?
  def two = 1
  private if ARGV.empty?
  def three = 6
  public
  def both(o) = [o.two, three]
end
class Hand
  def two = 0
  def two = 1
  protected :two if ARGV.empty?
  def peer(o) = o.two
end
s = Second.new
puts try(s, :two), try(s, :att), try(s, :ali), Second.new.send(:two)
puts try(Later.new, :two), try(Later.new, :three), Later.new.both(Later.new).inspect
puts try(Hand.new, :two), Hand.new.peer(Hand.new)
[-> { s.two }, -> { Later.new.two }, -> { Later.new.three }, -> { Hand.new.two }].each do |f|
  f.call
rescue NoMethodError => e
  puts e.message
end
