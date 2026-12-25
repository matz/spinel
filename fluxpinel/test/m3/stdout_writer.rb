# Kernel#puts, print, p, printf, putc and display on an object that $stdout
# holds, and warn on one that $stderr holds, end in its write
require "tmpdir"
require "delegate"
require "stringio"
path = File.join(Dir.tmpdir, "fx_writer_#{Process.pid}")
class W < DelegateClass(StringIO); end
class Only
  attr_reader :string
  def initialize = @string = +""
  def write(*a) = a.each { @string << _1.to_s }
end
class MMr
  attr_reader :string
  def initialize = @string = +""
  def method_missing(n, *a) = n == :write ? a.each { @string << _1.to_s } : super
  def respond_to_missing?(n, x = false) = n == :write || super
end
class MMn
  attr_reader :string
  def initialize = @string = +""
  def method_missing(n, *a) = n == :write ? a.each { @string << _1.to_s } : super
  def respond_to?(n, x = false) = n == :write || super
end
o = $stdout
e = $stderr
mk = {
  "sd_sio" => -> { s = StringIO.new; [SimpleDelegator.new(s), -> { s.string }] },
  "sd_file" => -> { f = File.open(path, "w"); [SimpleDelegator.new(f), -> { f.close; File.read(path) }] },
  "sd_stdout" => -> { [SimpleDelegator.new(o), -> { "" }] },
  "dc" => -> { s = StringIO.new; [W.new(s), -> { s.string }] },
  "only" => -> { w = Only.new; [w, -> { w.string }] },
  "mm_r" => -> { w = MMr.new; [w, -> { w.string }] },
  "mm_n" => -> { w = MMn.new; [w, -> { w.string }] },
}
mk.each do |name, make|
  %i[out err].each do |which|
    w, got = make.()
    begin
      which == :out ? $stdout = w : $stderr = w
      if which == :out
        puts "a", ["b"]
        puts
        print "c", "d"
        p 1, "e"
        printf "%d", 2
        putc 66
        putc "xy"
        7.display
        $stdout.write("!") if name != "none"
      else
        warn "w1", "w2"
        $stderr.write("!")
      end
    rescue => x
      $stdout = o
      o.puts "#{name} #{which} #{x.class} #{x.message[0, 80]}"
    ensure
      $stdout = o
      $stderr = e
    end
    o.puts "#{name} #{which} #{got.().inspect}"
  end
end

class Single
  attr_reader :log
  def initialize = @log = []
  def write(string) = @log << string
end
single = Single.new
$stdout = single
puts "a", "b\n"
print "c", "d"
putc "z"
4.display
$stdout = o
o.puts single.log.inspect

class Asked
  private def write(*) = 0
  def respond_to_missing?(name, all = false)
    STDOUT.puts "#{name} #{all.inspect}"
    super
  end
end
p Asked.new.respond_to?(:write, nil), Asked.new.respond_to?(:write, 1)
$real_stdout = o
def shape(w)
  o = $real_stdout
  $stdout = w
  yield
rescue NoMethodError => e
  o.puts "NoMethodError #{e.name}"
ensure
  $stdout = o
  o.puts w.got.inspect unless Bare === w
end
class Bare < BasicObject; def write(*a) = 0; end
shape(Bare.new) { puts "a" }
shape(Bare.new) { putc 66 }
shape(Bare.new) { Kernel.puts "a" }
shape(Bare.new) { pp 1 }
class Args; attr_reader :got; def initialize = @got = []; def write(*a) = (@got << a; 0); end
shape(Args.new) { pp 1 }
shape(Args.new) { $_ = "last"; print }
shape(Args.new) { $, = "-"; $\ = ";"; print "a", "b"; $, = nil; $\ = nil }
class Ary7; def to_ary = [7]; end
shape(Args.new) { puts Ary7.new }
shape(Args.new) { puts [nil]; puts nil; puts []; puts [[]] }
shape(Args.new) { a = [1]; a << a; puts a }
class FiveToS; def to_s = 5; end
# a to_s that gives no String is written as the default one
five = Args.new
$stdout = five
puts FiveToS.new
$stdout = $real_stdout
$real_stdout.puts five.got[0][0].start_with?("#<FiveToS:0x")
shape(Args.new) { p 1, "x" }
w = Args.new
d = SimpleDelegator.new(w)
$stdout = d
$stdout.puts "via delegator"
$stdout.print "pr"
$stdout.p "pe"
$stdout = o
o.puts w.got.inspect
# pp to a StringIO, and puts of objects with to_ary
class OwnIO < StringIO; end
[StringIO.new, OwnIO.new].each do |io|
  $stdout = io
  pp [1]
  pp 1
  pp "ab"
  $stdout = $real_stdout
  p io.string
end
class GivesInt; def to_ary = 5; end
class Hidden; private def to_ary = [7]; end
log = Args.new
$stdout = log
begin; puts GivesInt.new; rescue TypeError => e; $real_stdout.puts e.message; end
puts Hidden.new
$stdout = $real_stdout
p log.got
File.delete(path)

# puts takes the elements of an Array subclass itself, and putc the first
# character of a String subclass: no method of the subclass runs
class OwnIndex < Array
  def [](*) = raise("[]")
  def each = raise("each")
  def size = 0
  def length = 0
end
class OwnSlice < String
  def [](*) = "no"
end
class Parts
  def initialize = @got = []
  attr_reader :got
  def write(*a) = @got.concat(a)
end
old = $stdout
parts = Parts.new
$stdout = parts
puts OwnIndex.new([1, 2])
putc OwnSlice.new("xy")
putc "é!"
r = putc(OwnSlice.new("z!"))
$stdout = old
p parts.got, r

# a class or a module with a respond_to? of its own is asked
class Refuses
  def self.write(*) = nil
  def self.respond_to?(*) = false
end
module ModRefuses
  class << self
    def write(*) = nil
    def respond_to?(*) = false
  end
end
[Refuses, ModRefuses].each do |k|
  $stdout = k
  $stdout = old
  puts "#{k} taken"
rescue TypeError => e
  puts e.message
end

begin
  1.display($stdout, 2)
rescue ArgumentError => e
  puts e.message
end

# a class or a module in $stdout: its own write, by each way it can have one
$out = STDOUT
def note(*a) = $out.write(a.inspect, "\n")
module BySelf
  def self.write(*a) = note(:self, *a)
  def self.<<(a) = note(:app, a)
end
class BySingleton
  class << self
    def write(*a) = note(:singleton, *a)
    def <<(a) = note(:app, a)
  end
end
module Writes
  def write(*a) = note(:extend, *a)
  def <<(a) = note(:app, a)
end
module ByExtend
  extend Writes
end
module ByFunction
  module_function
  def write(a) = note(:function, a)
  public_class_method def self.<<(a) = note(:app, a)
end
module OwnPuts
  def self.write(*a) = note(:write, *a)
  def self.puts(*a) = note(:puts, *a)
  def self.putc(*a) = note(:putc, *a)
  def self.<<(a) = note(:app, a)
end
class ToByte
  def to_int = 66
  def inspect = "ToByte"
end
list = []
def list.write(*a) = note(:array, *a)
def list.<<(a) = note(:app, a)
old = $stdout
err = $stderr
[BySelf, BySingleton, ByExtend, ByFunction, OwnPuts, list].each do |x|
  $stdout = x
  puts "a"
  print "b"
  p 1
  putc "c"
  putc ToByte.new
  printf "%d", 2
  3.display
  Kernel.puts [5]
  $stdout = old
  $stderr = x
  warn "w"
  $stderr = err
end

$stdout = BySelf
wrong = [2**31, -2**31 - 1, nil, Object.new].map do |v|
  putc v
rescue RangeError, TypeError => e
  "#{e.class}: #{e.message}"
end
$stdout = old
puts wrong

bare = BasicObject.new
def bare.write(*a) = ::Object.new.send(:note, :basic, *a)
$stdout = bare
missed = begin
  puts "x"
rescue NoMethodError => e
  e.name
end
print "y"
$stdout = old
p missed

# a function of Kernel a delegator hands on runs on the delegator
module Kernel
  module_function def own_self = self
end
p SimpleDelegator.new(Object.new).method_missing(:own_self).class

# a puts or putc the program gives Class or Module, and a respond_to? of a
# builtin object, are seen
class Class
  def puts(*a) = note(:Class_puts, *a)
  def putc(*a) = note(:Class_putc, *a)
end
module Spoken
  def self.write(*a) = note(:spoken, *a)
end
class Said
  def self.write(*a) = note(:said, *a)
end
[Said, Spoken].each do |x|
  $stdout = x
  puts "a"
  putc "b"
  $stdout = old
end
class Class
  remove_method :puts, :putc
end
silent = [1]
def silent.write(*) = nil
def silent.respond_to?(*) = false
begin
  $stdout = silent
  $stdout = old
  puts "taken"
rescue TypeError => e
  puts e.message
end

# to_int is called once, and a to_s that returns no String gives the default
class NilInt
  def to_int
    $out.write("to_int\n")
    nil
  end
end
class TextInt
  def to_int = "s"
end
class NoText
  def self.to_s = 1
end
seen = []
keep = Object.new
keep.define_singleton_method(:write) { |*a| seen.concat(a) }
$stdout = keep
wrong = [NilInt.new, TextInt.new].map do |v|
  putc v
rescue TypeError => e
  e.message
end
puts NoText
puts Hash.new.tap { |h| h.define_singleton_method(:to_s) { 5 } }
$stdout = old
puts wrong, seen.map { |x| x.sub(/0x\h+/, "0x") }
