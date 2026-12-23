# `obj.extend(M)` on an instance of a class whose body holds an
# `include` of a module under a run-time condition builds, and the
# extended object answers by its singleton chain.
module Soft
  def whisper = "soft"
end
module Loud
  def whisper = "loud " + super
end
module Quiet
  def hush = "quiet"
end

class Base
  include Soft if ARGV.size > 99
end
b = Base.new
b.extend(Soft)
p b.whisper

class Held
  include Soft if ARGV.empty?
end
h = Held.new
p h.whisper
h.extend(Loud)
p h.whisper

class Other
  include Quiet if ARGV.size > 99
end
o = Other.new
q = Other.new
o.extend(Quiet)
p o.hush
begin
  p q.hush
rescue NoMethodError => e
  p e.message
end
