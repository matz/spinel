# A method NilClass has, called on a value that is an object of one class
# of the program's or nil: nil answers as NilClass does, whatever the
# class's own method of the name answers.
class Plain
  attr_reader :n
  def initialize(n) = @n = n
end

class Loud
  def initialize(n) = @n = n
  def to_s = 42
  def inspect = :insp
  def dup = :mine
  def clone = :mine_too
  def respond_to?(m, priv = false) = true
  def hash = "h"
  def to_a = 1
  def to_h = :h
  def frozen? = :yes
  def freeze = :frozen
  def display = :shown
  def then = :thenned
  def instance_of?(k) = :io
  def kind_of?(k) = :kind
  def class = :klass
  def methods = :ms
  def instance_variables = :ivs
  def instance_variable_get(n) = :ivg
  def send(*a) = :sent
  def public_send(*a) = :psent
  def =~(o) = :match
  def <=>(o) = 7
  def ==(o) = :eq
  def eql?(o) = :eql
  def equal?(o) = :equal
  def nil? = :nilp
  def itself = :me
end

def plain(i) = i > 0 ? Plain.new(i) : nil
def loud(i) = i > 0 ? Loud.new(i) : nil

def show(v)
  s = v.inspect
  s = "#<Plain>" if s.start_with?("#<Plain")
  s
end

def try
  show(yield)
rescue NoMethodError => e
  "NoMethodError"
rescue FrozenError => e
  "FrozenError"
end

[0, 1].each do |i|
  f = plain(i)
  puts "plain #{i}"
  puts try { f.frozen? }
  puts try { f.object_id.is_a?(Integer) }
  puts try { f.methods.include?(:to_a) }
  puts try { f.instance_variables }
  puts try { f.instance_variable_get(:@n) }
  puts try { f.instance_variable_defined?(:@n) }
  puts try { f.to_a }
  puts try { f.to_h }
  puts try { f.to_i }
  puts try { f.to_f }
  puts try { f.to_r }
  puts try { f.to_c }
  puts try { f.rationalize }
  puts try { f =~ 1 }
  puts try { f <=> nil }
  puts try { f <=> 1 }
  puts try { f.equal?(nil) }
  puts try { f.eql?(nil) }
  puts try { f & true }
  puts try { f | 1 }
  puts try { f ^ nil }
  puts try { f.dup }
  puts try { f.clone }
  puts try { f.respond_to?(:n) }
  puts try { f.class }
  puts try { f.nil? }
  puts try { f.to_s.size > 5 }
end

[0, 1].each do |i|
  b = loud(i)
  puts "loud #{i}"
  puts try { b.to_s }
  puts try { b.inspect }
  puts try { b.dup }
  puts try { b.clone }
  puts try { b.respond_to?(:n) }
  puts try { b.hash == nil.hash }
  puts try { b.to_a }
  puts try { b.to_h }
  puts try { b.frozen? }
  puts try { b.freeze }
  puts try { b.then }
  puts try { b.instance_of?(NilClass) }
  puts try { b.kind_of?(NilClass) }
  puts try { b.class }
  puts try { b.methods.is_a?(Array) }
  puts try { b.instance_variables }
  puts try { b.instance_variable_get(:@n) }
  puts try { b.send(:inspect) }
  puts try { b.public_send(:to_s) }
  puts try { b =~ 1 }
  puts try { b <=> nil }
  puts try { b <=> "s" }
  puts try { b == nil }
  puts try { b.eql?(nil) }
  puts try { b.equal?(nil) }
  puts try { b.nil? }
  puts try { b.itself }
  puts try { b.itself.class }
end

# nil handed to a parameter, held in an ivar, read through a reader
class Holder
  attr_accessor :b
  def initialize(b) = @b = b
  def texts = [@b.to_s, @b.dup, b.to_s, b.frozen?, b.to_a]
end
def texts(b) = [b.to_s, b.dup, b.frozen?, b.to_h]
def opt(b = nil) = b.to_s
p texts(nil)
p texts(Loud.new(1))
p Holder.new(nil).texts
p Holder.new(Loud.new(2)).texts
p opt, opt(Loud.new(3))

# the receiver and the arguments are evaluated once
$log = []
def pick(i) = ($log << :recv; loud(i))
def arg = ($log << :arg; "a")
p pick(0) <=> arg, pick(1) <=> arg, $log

# a statement, a condition, a safe call
x = loud(0)
x.freeze
puts(x.frozen? ? "frozen" : "not frozen")
p x&.to_s
y = loud(1)
p y&.to_s

# a copy of such a parameter, a keyword parameter, an ivar no initialize writes
class Link
  attr_accessor :peer
  def initialize(n) = @n = n
  def to_s = 7
  def dup = :mine
end
def copy(b) = (y = b; [y.to_s, y.dup])
def kw(b:) = [b.to_s, b.dup]
p copy(nil), copy(Link.new(1))
p kw(b: nil), kw(b: Link.new(1))
q = Link.new(3)
p q.peer.to_s, q.peer.dup
q.peer = Link.new(4)
p q.peer.to_s, q.peer.dup
