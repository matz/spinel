# A send by a run-time name on a class reaches a `class << self`
# attr_accessor's reader and writer, the class's own and an ancestor's.
class P
  class << self
    attr_accessor :x
    attr_reader :r
  end
end
class C < P; end
P.x = 4
p P.x
p P.send([:x, :itself][ARGV.size])
C.x = 5
p C.send([:x, :itself][ARGV.size])
p C.send([:x=, :itself][ARGV.size], 7), C.x
p P.public_send([:r, :itself][ARGV.size])
k = [P, C][ARGV.size + 1]
p k.send([:x, :itself][ARGV.size])
