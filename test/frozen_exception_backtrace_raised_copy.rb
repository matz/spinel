# A frozen exception given a backtrace (set_backtrace) is raised as an
# unfrozen copy, which takes the cause, as CRuby raises it: Active Model's
# Attribute::Uninitialized#value! raises a frozen error constant. A frozen
# exception with no backtrace is raised itself, takes no cause, and keeps
# its backtrace nil.
FROZEN = StandardError.new("frozen").tap { |error| error.set_backtrace([].freeze) }.freeze

def reraise(message)
  raise ArgumentError, message
rescue ArgumentError
  begin
    raise FROZEN
  rescue StandardError => e
    e
  end
end

first = reraise("first")
second = reraise("second")
p first.cause&.message, second.cause&.message
p first.equal?(FROZEN), first.equal?(second), first.frozen?, FROZEN.cause

B = StandardError.new("b").tap { |e| e.set_backtrace(["here:1"]) }.freeze
N = StandardError.new("n").freeze
def m1(ex)
  raise "outer"
rescue
  begin
    raise ex
  rescue
    $!
  end
end
def m2(ex) = (raise ex rescue $!)
def m3(ex)
  raise ex
rescue StandardError => e
  [e.equal?(ex), e.frozen?, e.backtrace, e.message]
end
[B, N].each do |ex|
  a = m1(ex); p [a.equal?(ex), a.cause&.message, a.backtrace]
  b = m2(ex); p [b.equal?(ex), b.backtrace]
  p m3(ex)
end
c = begin; raise B; rescue => e; e; end
d = begin; raise c; rescue => e; e; end
p [c.equal?(d), c.frozen?, d.message]
class MyErr < StandardError
  def initialize(m = "my") = super
end
Q = MyErr.new.tap { |e| e.set_backtrace([]) }.freeze
r = begin; raise "z"; rescue; begin; raise Q; rescue MyErr => e; e; end; end
p [r.class, r.equal?(Q), r.cause&.message, r.message]
p N.backtrace, B.backtrace

# an ivar set by a computed name is kept beside the object, and the raised
# copy has it too
class NoteError < StandardError; end
note_names = ["@note", "@code"]
ne = NoteError.new("noted")
ne.instance_variable_set(note_names[0], "kept")
ne.set_backtrace(["x:1"])
ne.freeze
begin
  raise ne
rescue NoteError => r
  p r.equal?(ne), r.frozen?, r.instance_variable_get(:@note)
end
