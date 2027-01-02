# A def behind a statement that may raise, in a begin of a class body, has the visibility of the word above it
class K
  begin
    Integer("3")
    def pub = hid
    private
    def hid = 1
    protected
    def prot = 2
    public
    def open = 3
    private def one = 4
    def two = 5
    private :two
    attr_reader :r
    private :r
  rescue ArgumentError
    p :no
  end
  def same?(o) = o.prot == prot
end
k = K.new
p k.pub, k.open, k.same?(K.new)
%i[hid prot one two r].each do |n|
  p k.respond_to?(n), k.respond_to?(n, true)
end
[-> { k.hid }, -> { k.prot }, -> { k.one }, -> { k.two }, -> { k.r }].each do |f|
  f.call
rescue NoMethodError => e
  puts e.message
end
p K.private_instance_methods(false).sort, K.protected_instance_methods(false), K.public_instance_methods(false).sort
p k.send(:hid), k.public_send(:open)

# ...and in a body with a rescue of its own
class Hides
  @seen = [1]
  def pub = hid
  private
  def hid = 4
  [2, 3].each { |n| @seen << n }
rescue ArgumentError => e
  puts e.message
end
begin
  Hides.new.hid
rescue NoMethodError => e
  puts e.message
end

# a program that may have a definition hook
class Other
  @b = proc { self.class }
  define_method(:z, &@b)
end
class Hooked
  def pub = hid
  private
  def hid = 4
rescue ArgumentError => e
  puts e.message
end
p Hooked.new.pub
begin
  Hooked.new.hid
rescue NoMethodError => e
  puts e.message
end

# a later def outside the begin
class Later
  begin
    Integer("3")
    private
    def hid = 1
  rescue ArgumentError
    p :no
  end
  def hid = 2
  public
  def three = 3
end
begin
  p Later.new.hid
rescue NoMethodError => e
  puts e.message
end
class Sub < Later
  def go = hid
end
p Sub.new.go, Later.new.three
# ...but not of a def given to a word that raised ahead of it
class Args
  begin
    private :none, def given = 4
  rescue NameError => e
    puts e.message
  end
end
p Args.new.given
# ...nor of one that a class above gives by an attr_* or a Struct member, which a skipped def leaves in place
class WithReader; attr_reader :m; def initialize = @m = 5; end
class Skips < WithReader
  begin
    Integer("bad")
    private
    def m = 99
  rescue ArgumentError
  end
end
p Skips.new.respond_to?(:m), Skips.public_method_defined?(:m)
class SkipsMember < Struct.new(:m)
  begin
    Integer("bad")
    private
    def m = 99
  rescue ArgumentError
  end
end
p SkipsMember.new(1).respond_to?(:m), SkipsMember.public_method_defined?(:m)
# ...while a method of a Struct's that is no member is private where it is defined
class NoMember < Struct.new(:m)
  begin
    Integer("3")
    private
    def hidden = 7
  rescue ArgumentError
  end
end
p NoMember.new(1).respond_to?(:hidden), NoMember.new(1).respond_to?(:m)
begin
  NoMember.new(1).hidden
rescue NoMethodError => e
  puts e.message
end
# a skipped one leaves the builtin's own in place, too
class OwnSize < Struct.new(:m)
  begin
    Integer("bad")
    private
    def size = 99
  rescue ArgumentError
  end
end
p OwnSize.new(1).respond_to?(:size), OwnSize.public_method_defined?(:size)
class OwnMap
  include Enumerable
  def each = yield(1)
  begin
    Integer("bad")
    private
    def map = 99
  rescue ArgumentError
  end
end
p OwnMap.new.respond_to?(:map)
class DataWriter < Data.define(:m)
  begin
    Integer("3")
    private
    def m=(v)
      v
    end
  rescue ArgumentError
  end
end
begin
  DataWriter.new(m: 1).m = 2
rescue NoMethodError => e
  puts e.message
end
# ...of the module the class includes alone, reopened or not
module Enumerable; end
class Reopened
  include Enumerable
  def each = yield(1)
  begin
    Integer("bad")
    private
    def map = 1
  rescue ArgumentError
  end
end
p Reopened.new.respond_to?(:map)
class Ordered
  include Comparable
  def <=>(o) = 0
  begin
    Integer("3")
    private
    def size = 1
    def clamp(a, b) = 3
  rescue ArgumentError
  end
end
p Ordered.new.respond_to?(:size)
# ...on the class side
class SeededAbove
  class << self
    attr_reader :m
    def seed = @m = 5
  end
end
class SkipsReader < SeededAbove
  seed
  class << self
    begin
      Integer("bad")
      private
      def m = 99
    rescue ArgumentError
    end
  end
end
p SkipsReader.respond_to?(:m)
p SkipsReader.m
class HidesOwn
  class << self
    begin
      Integer("3")
      private
      def hid = 99
    rescue ArgumentError
    end
    public
    def pub = hid
  end
end
p HidesOwn.respond_to?(:hid), HidesOwn.pub
begin
  HidesOwn.hid
rescue NoMethodError => e
  puts e.message
end
class ExtendsOnly
  extend Comparable
  def <=>(o) = 0
  begin
    Integer("3")
    private
    def clamp(a) = a
  rescue ArgumentError
  end
  public
  def pub = clamp(4)
end
p ExtendsOnly.new.pub, ExtendsOnly.new.respond_to?(:clamp)
