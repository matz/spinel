# Hash#<=, <, >=, >, merge, update and replace convert the argument with
# to_hash, one that method_missing answers included.
require "json"
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message.sub(/0x\h+/, "X")}"
end
class TH; def initialize(h) = (@h = h); def to_hash = @h; end
class Eq; def to_hash = {a: 1}; def ==(o) = (puts("== called with #{o.class}"); :yes); end
class Eqf; def to_hash = {a: 1}; def ==(o) = false; end
class MM
  def method_missing(n, *a) = n == :to_hash ? {mm: 1, a: 1} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
class Bad; def to_hash = 5; end
class No2; def to_hash = {a: 1}; def respond_to?(n, p = false) = (n == :to_hash ? false : super); end
class No1; def to_hash = {a: 1}; def respond_to?(n) = (n == :to_hash ? false : super); end
class Yes1; def to_hash = {a: 1}; def respond_to?(n) = true; end
class Dm1; def to_hash = {a: 1}; define_method(:respond_to?) { |n| n != :to_hash }; end
class Dm1y; def to_hash = {a: 1}; define_method(:respond_to?) { |n| true }; end
class Dm2; def to_hash = {a: 1}; define_method(:respond_to?) { |n, p = false| n != :to_hash }; end
class Lam; def to_hash = {a: 1}; define_method(:respond_to?, ->(n) { n != :to_hash }); end
class Meth; def to_hash = {a: 1}; def one(n) = n != :to_hash; define_method(:respond_to?, instance_method(:one)); end
class Ali; def to_hash = {a: 1}; def one(n) = n != :to_hash; alias_method :respond_to?, :one; end
class Opt; def to_hash = {a: 1}; define_method(:respond_to?) { |n, priv = false| priv }; end
class Kw; def to_hash = {a: 1}; define_method(:respond_to?) { |n, k: 1| true }; end
class Rtm1; def method_missing(n, *a) = n == :to_hash ? {a: 1} : super; def respond_to_missing?(n) = true; end
class MmOnly; def method_missing(n, *a) = n == :to_hash ? {a: 1} : super; end
h = {a: 1}
[["th", TH.new({a: 1})], ["big", TH.new({a: 1, b: 2})], ["mm", MM.new], ["bad", Bad.new], ["no2", No2.new], ["no1", No1.new], ["yes1", Yes1.new], ["mmonly", MmOnly.new], ["opt", Opt.new], ["kw", Kw.new], ["rtm1", Rtm1.new], ["dm1", Dm1.new], ["dm1y", Dm1y.new], ["dm2", Dm2.new], ["lam", Lam.new], ["meth", Meth.new], ["ali", Ali.new], ["obj", Object.new]].each do |n, o|
  %i[<= < >= > == != eql? merge update replace merge!].each do |op|
    t("#{n} #{op}") { h.dup.__send__(op, o) }
  end
  t("#{n} merge blk") { h.merge(o) { |k, a, b| [a, b] } }
end
t("eq") { h == Eq.new }
t("eq lit") { {a: 1} == Eq.new }
t("eqf") { {a: 1} == Eqf.new }
t("ne") { {a: 1} != Eq.new }
t("lit <=") { {a: 1} <= TH.new({a: 1}) }
t("case") { case Eq.new when {a: 1} then 1 else 2 end }
t("include") { [{a: 1}].include?(TH.new({a: 1})) }

# a class or a module with a to_hash of its own converts too
class Cls; def self.to_hash = {a: 1}; end
module Md; def self.to_hash = {a: 1}; end
class No; def self.to_hash = {a: 1}; def self.respond_to?(n, p = false) = n == :to_hash ? false : super; end
class Smm; def self.method_missing(n, *a) = n == :to_hash ? {a: 1} : super; end
class SBad; def self.to_hash = 3; end
module Ex; def to_hash = {a: 1}; end
class Ext; extend Ex; end
[Cls, Md, No, Smm, SBad, Ext, Integer].each do |o|
  %i[<= < >= > merge update replace].each { |op| t("#{o} #{op}") { {a: 1}.send(op, o) } }
end

# a method_missing which leaves by a return of its block
class Nl
  def initialize(&b) = @b = b
  def method_missing(n, *a) = n == :to_hash ? @b.call : super
  def respond_to_missing?(n, p = false) = n == :to_hash
end
def left(op) = ({a: 1}.send(op, Nl.new { return :out }); :after)
%i[<= merge replace].each { |op| t("left #{op}") { left(op) } }

# a to_hash which writes the receiver, a typed Hash of JSON.parse too
class W; def initialize(h) = @h = h; def to_hash = (@h["a"] = 2; {"a" => 2}); end
%i[<= < >= > merge].each do |op|
  t("json #{op}") { h = JSON.parse('{"a":1}'); [h.send(op, W.new(h)), h] }
  t("write #{op}") { h = {"a" => 1, "b" => 2}; [h.send(op, W.new(h)), h] }
end
