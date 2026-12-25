# respond_to? of a class method a later def makes answers false in a block, as
# the call there raises, also beside a send whose name only the run knows
class C; end
a = [1]
a.each do
  p(C.respond_to?(:z) ? C.z : :none)
  p C.respond_to?(:z)
  begin
    p C.z
  rescue NoMethodError => e
    puts e.class
  end
  p defined?(C.z)
end
def C.z = 1
a.each { p(C.respond_to?(:z) ? C.z : :none) }

module M; end
[3].map do |v|
  if M.respond_to?(:z)
    puts M.z(v)
  else
    puts "absent"
  end
end
module M
  def self.z(v) = v + 1
end
[3].map { |v| puts M.respond_to?(:z) ? M.z(v) : 0 }

class K; end
def keep(&b) = $b = b
keep { p(K.respond_to?(:z) ? K.z : :none) }
$b.call
def K.z = 2
$b.call

p C.send([:respond_to?, :itself][ARGV.size], :w, true)
p C.send(ARGV[0] || :respond_to?, :z, true)
