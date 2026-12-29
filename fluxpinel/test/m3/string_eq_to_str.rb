# String#== with an operand that has a to_str: the == of the operand
# answers, and to_str is not called.

class Name
  attr_accessor :name
  def initialize(n) = @name = n
  def ==(other) = (puts "== #{other.inspect}"; name == other)
  def to_str = (puts "to_str"; name.to_str)
end
m = Name.new("Anon")
p "Anon" == m, "Other" == m, m == "Anon", "Anon" != m
p "Anon".eql?(m), "Anon".equal?(m), ["Anon"] == [m], ["Anon"].include?(m)
p "x" + m

# no ==: the default of Object answers
class Plain
  def to_str = "p"
end
q = Plain.new
p "p" == q, q == "p", "p" + q

# no to_str
class Bare; end
p "p" == Bare.new

# A BasicObject proxy with undef_method :==, its own respond_to? and
# method_missing
class StrProxy < BasicObject
  undef_method :==
  def initialize(target) = @target = target
  def respond_to?(m, priv = false) = @target.respond_to?(m, priv)
  def method_missing(m, *a, &b) = @target.__send__(m, *a, &b)
end

p1 = StrProxy.new("foo")
p proxy_eq: ["foo" == p1, "foo" != p1, "bar" == p1, "bar" != p1, ["foo"] == [p1], { a: "foo" } == { a: p1 }]

# respond_to_missing? returns true for :to_str
class MissingStr
  def respond_to_missing?(m, _priv = false) = m == :to_str
  def ==(other) = other == "abc"
end
p missing_str: ["abc" == MissingStr.new, "xyz" == MissingStr.new, ["abc"] == [MissingStr.new]]

# a singleton to_str
o = Object.new
def o.to_str = "hi"
def o.==(other) = other == "hi"
p singleton_to_str: ["hi" == o, "no" == o]

# a private to_str: String#== returns false and calls no == of the operand
class PrivStr
  def ==(_other) = true
  private
  def to_str = "foo"
end
p priv_to_str: ["foo" == PrivStr.new, ["foo"] == [PrivStr.new]]

# a public to_str, which String#== calls none of
class PubStr
  def to_str = raise("should not be called")
  def ==(other) = other == "ok"
end
p pub_to_str: ["ok" == PubStr.new, "no" == PubStr.new]

# undef_method :== and a respond_to? for :to_str: NoMethodError
class UndefEq < BasicObject
  undef_method :==
  def respond_to?(m, _priv = false) = m == :to_str
end
begin
  "foo" == UndefEq.new
rescue ::NoMethodError => e
  p undef_eq_err: e.class
end

# a Module with a singleton to_str and ==, and a Module subclass proxy with
# undef_method :==
module ModStr
  def self.to_str = "foo"
  def self.==(other) = other == "foo"
end
class SubModProxy < Module
  undef_method :==
  def initialize(target) = @target = target
  def respond_to?(m, priv = false) = @target.respond_to?(m, priv)
  def method_missing(m, *a, &b) = @target.__send__(m, *a, &b)
end
sm = SubModProxy.new("foo")
p mod_eq: ["foo" == ModStr, "bar" == ModStr, ["foo"] == [ModStr], "foo" == sm, "foo" != sm, "bar" == sm, ["foo"] == [sm]]

# a respond_to? that runs GC.start, for a BasicObject proxy and a Module
# subclass proxy: the String and the operand of == are kept by the collector
class GcProxy < BasicObject
  undef_method :==
  def initialize(target) = @target = target
  def respond_to?(m, priv = false) = (::GC.start; @target.respond_to?(m, priv))
  def method_missing(m, *a, &b) = @target.__send__(m, *a, &b)
end
class GcModProxy < Module
  undef_method :==
  def initialize(target) = @target = target
  def respond_to?(m, priv = false) = (GC.start; @target.respond_to?(m, priv))
  def method_missing(m, *a, &b) = @target.__send__(m, *a, &b)
end
gc_res = 3.times.map do |i|
  s = "gc#{i}" * 2
  [s == GcProxy.new(s.dup), s == GcModProxy.new(s.dup), "x#{i}" == GcProxy.new(s.dup), [s] == [GcModProxy.new(s.dup)]]
end
p gc_respond_to: gc_res

# the String of Array#include? is held in $arr alone, and respond_to? clears
# $arr and runs GC.start before String#== reads the String again
$arr = ["hello_" + "world_" + "1234567890"]
class MutProxy < BasicObject
  undef_method :==
  def initialize(t) = @t = t
  def respond_to?(m, priv = false)
    $arr.clear
    ::GC.start
    50.times { |i| "overwrite_" + i.to_s }
    @t.respond_to?(m, priv)
  end
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
end
p gc_cleared_holder: $arr.include?(MutProxy.new("hello_world_1234567890"))
