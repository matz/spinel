# A constant that a const_set or `::N = v` gives a value after a block that
# reads it, or beside another write of it, is not read as the plain write.
module M; end
module N; end

def unused = Class.new { include LATE }
puts "start"
Object.const_set(:LATE, 20)
p LATE

PICKED = N if ARGV.empty?
Object.const_set(:PICKED, 10) unless defined?(PICKED)
p Class.new { include PICKED }.include?(N)

ROOTED = N if ARGV.empty?
::ROOTED = 10 unless defined?(ROOTED)
class A; include ROOTED; end
p A.include?(N), A.include?(M)

TWICE = 10
Object.const_set(:TWICE, 20) if TWICE == 10
p TWICE

::ONCE = M
class B; include ONCE; end
p B.include?(M)
