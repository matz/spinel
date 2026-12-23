# An exception's attribute writer that an undef or a remove_method took
# away, called on a value whose class only the run knows, and the value of
# an assignment that has no type of its own.
class Gone < StandardError
  attr_accessor :code
  undef code=
end
class Below < Gone
end
class Removed < StandardError
  attr_accessor :code
  remove_method :code=
end
class Kept < StandardError
  attr_accessor :code
end
class Quiet < StandardError
  attr_accessor :note
  undef note=
end

def try
  yield
rescue NoMethodError => n
  puts n.message
end

[Gone, Below, Removed, Kept, IOError].each do |k|
  begin
    raise k
  rescue Gone, Removed, Kept, IOError => e
    p k
    try { e.code = 1 }
    try { e.send(:code=, 2) }
    try { e.public_send(:code=, 3) }
    try { $!.code = 4 }
    try { p e.code }
  end
end

begin
  raise Quiet
rescue Quiet, IOError => e
  p e.respond_to?(:note=), e.respond_to?(:note)
  try { e.note = 1 }
end

# `&.` and a proc's tail, written or not
class Slot < StandardError
  attr_accessor :a, :b, :c, :d
  def initialize(m = "slot")
    super
    @a = 1
    @b = 2
    @c = 3
    @d = 4
  end
end

def safe(k, w)
  raise k
rescue Slot, IOError => e
  e&.a = nil if w
  e.a
end

def tail(k, w)
  raise k
rescue Slot, IOError => e
  w ? (e.b = []) : 0
end

def held(k, w)
  raise k
rescue Slot, IOError => e
  pr = proc { |v| e.c = v }
  p pr.call(5) if w
  e.c
end

def plain(k)
  raise k
rescue Slot, IOError => e
  e.d = nil
  e.d
end

p safe(Slot, false), safe(Slot, true)
p tail(Slot, false), tail(Slot, true)
p held(Slot, false), held(Slot, true)
p plain(Slot)
try { safe(IOError, true) }

# an Integer or nil a method of the exception's gives
class Finder < StandardError
  attr_accessor :pos
  def at(s) = s.index("x")
end
begin
  raise Finder
rescue Finder, IOError => e
  p e.at("ax"), e.at("a"), e&.at("a")
  pr = proc { |s| e.pos = e.at(s) }
  p pr.call("x"), pr.call("k"), e.pos
end

# a writer a module takes away, and a parent's remove_method
module Undone
  attr_accessor :size
  undef size=
end
module Dropped
  attr_accessor :size
  remove_method :size=
end
module Front
  attr_accessor :size
  undef_method :size=
end
class IncUndone < StandardError
  include Undone
end
class IncDropped < StandardError
  include Dropped
end
class PreFront < StandardError
  prepend Front
  attr_accessor :size
end
class Sized < StandardError
  attr_accessor :size
  remove_method :size=
end
class BelowSized < Sized
end
[IncUndone, IncDropped, PreFront, BelowSized].each do |k|
  begin
    raise k
  rescue Undone, Dropped, Front, Sized, IOError => e
    try { e.size = 5 }
    try { e.send(:size=, 6) }
    p e.size
  end
end

# the value of a block, called on where the method yields
class Held < StandardError
  attr_accessor :v
end
def shown = puts(yield.inspect)
begin
  raise Held
rescue Held, IOError => e
  shown { e.v = [] }
  shown { e.v = {} }
  shown { e.v = 5; e.v }
  shown { e.v = "s"; e.v }
  shown { e.v = { k: 1 }; e.v[:k] }
end

# a writer that comes back is not there for a write before it does
class Returns < StandardError
  attr_accessor :height
  undef height=
end
module Gives
  attr_accessor :height
  undef height=
end
class Given < StandardError
  include Gives
end
class Over < StandardError
  attr_accessor :height
end
class Under < Over
  undef_method :height=
end
[Returns, Given, Under].each do |k|
  begin
    raise k
  rescue Returns, Given, Under, IOError => e
    try { e.height = 1 }
    try { e&.height = 1 }
    try { e.height, y = 1, 2 }
    p e.height
  end
end
class Returns
  attr_writer :height
end
module Gives
  attr_writer :height
end
class Under
  attr_writer :height
end

# respond_to? after an undef under a condition that runs
class Asked < StandardError
  attr_accessor :note
end
class BelowAsked < Asked
end
if ARGV.empty?
  class Asked
    undef note=
  end
end
begin
  raise Asked
rescue Asked, IOError => e
  p e.respond_to?(:note=), e.respond_to?(:note)
  try { e.note = 1 }
  p e.note
end

# a writer a visibility word closes after a first call of the method that writes
module Shut
  attr_accessor :width
end
class Lent < StandardError
  include Shut
end
module Hidden
  attr_accessor :shade
end
class Shady < StandardError
  include Hidden
end
def caught(k)
  raise k
rescue Lent, Shady, IOError => e
  e
end
def widen(e, v)
  e.width = v
rescue NoMethodError => n
  n.class
end
def darken(e, v)
  e.shade = v
rescue NoMethodError => n
  n.class
end
widen(caught(Lent), 1)
darken(caught(Shady), 1)
module Shut
  protected :width=
end
module Hidden
  private :shade=
end
e = caught(Lent)
p widen(e, 2), e.width
e = caught(Shady)
p darken(e, 2), e.shade

# a name the runtime reads from the exception itself: the class with only the writer stores
class Worded < StandardError
  attr_writer :message
  def said = @message
end
class Both < StandardError
  attr_accessor :message
end
begin
  raise Worded
rescue Worded, IOError => e
  e.message = "changed"
  p e.said
  a = [e, 3]
  a[0].message, x = "again", 0
  p e.said, x
end

# ... and the class with the reader too does not store what its reader does not give
def told(e)
  e.message = "changed"
  e.message == "changed"
rescue NoMethodError
  true
end
begin
  raise Both
rescue Worded, Both => e
  p told(e)
end
