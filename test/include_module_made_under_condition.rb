# An include of a module whose header is under a condition the run decides:
# its methods where the header ran, NameError where it did not.
if ARGV.empty?
  module L
    def shout = :l
  end
end
include L
p shout
p self.shout
p Object.new.shout
def f = shout
p f
unless ARGV.size > 99
  module M2
    def whisper = :m
  end
end
class K
  include M2
end
p K.new.whisper
if ARGV.size > 5
  module N
    def nope = :n
  end
end
begin
  include N
rescue NameError => e
  p e.message
end
