# Verify proc_literals_reaching complete-vs-capped memoization and captured
# define_method locals: reaching `shared` first at depth 16 (where its lambda
# is cut off at depth 17) must not prevent a shorter branch at depth 2 from
# finding both lambdas and widening their parameters.

def call_blk
  yield "spinel"
end

shared = ->(s) { s.upcase }
d1 = shared
d2 = d1
d3 = d2
d4 = d3
d5 = d4
d6 = d5
d7 = d6
d8 = d7
d9 = d8
d10 = d9
d11 = d10
d12 = d11
d13 = d12
d14 = d13
other = ->(s) { s.reverse }
pr = ARGV.size == 99 ? d14 : (ARGV.size == 0 ? shared : other)
p call_blk(&pr)

class CapturedProc
  def self.install
    cap = ARGV.size == 0 ? ->(s) { s.upcase } : ->(s) { s.downcase }
    define_method(:run) do
      p1 = cap
      p1 = cap
      call_blk(&p1)
    end
  end
  install
end

p CapturedProc.new.run
