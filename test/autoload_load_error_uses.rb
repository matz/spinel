# The LoadError an autoload's file raised, at uses inside methods, blocks,
# lambdas, loops and operands, and for a path that names no file.
$LOAD_PATH.unshift File.join(__dir__, "autoload_load_error")
module AleLib
  autoload :Partial, 'partial_feature'
  autoload :Nofile, 'ale_no_such_file_at_all'
end
class User
  def initialize = @k = nil
  def get(a) = [a, AleLib::Partial]
  def make = @k ||= AleLib::Partial::K.new
  def lam = -> { AleLib::Partial::X }
  def kase(v)
    case v
    when AleLib::Partial then 1
    else 2
    end
  end
  def isa(v) = v.is_a?(AleLib::Partial::K)
  def cls = Class.new(AleLib::Partial::K)
  def never = Class.new(AleLib::Partial::K)
  def resc
    raise "x"
  rescue AleLib::Partial::Err => e
    1
  end
end
u = User.new
def try(n)
  r = yield
  puts "#{n} #{r.inspect}"
rescue LoadError => e
  puts "#{n} #{e.class} #{e.message[0, 14]}"
rescue => e
  puts "#{n} other #{e.class}"
end
def say(x) = (puts "say #{x}"; x)
try(1) { u.get(say(1)) }
try(2) { u.make }
l = u.lam
try(3) { l.call }
try(4) { u.kase(1) }
try(5) { u.isa(1) }
try(6) { u.cls }
try(7) { say(2) + AleLib::Partial::X }
try(8) { u.resc }
i = 0
while i < 2
  i += 1
  try(9) { AleLib::Partial.hello }
end
try(10) { [1, 2].map { |x| AleLib::Partial } }
try(11) { x = AleLib::Partial; x }
try(12) { AleLib::Partial.respond_to?(:hello) }
try(13) { AleLib.constants }
try(14) { "#{AleLib::Partial}" }
try(15) { AleLib::Partial.const_get(:X) }
try(16) { say(:recv).then { AleLib::Partial } }
try(17) { AleLib.const_defined?(:Partial) ? 1 : 2 }
try(18) { defined?(AleLib::Partial::X) }
try(19) { defined?(AleLib::Partial.hello) }
module AleLib
  def self.bare = Nofile
  def self.dbare = defined?(Nofile)
  class In
    def bare = Nofile.new
  end
end
begin
  AleLib.bare
rescue LoadError => e
  puts e.message
end
p AleLib.dbare
begin
  AleLib::In.new.bare
rescue LoadError => e
  puts e.message
end
begin
  AleLib.const_get(:Nofile)
rescue LoadError => e
  puts e.message
end
p AleLib.const_defined?(:Nofile)
autoload :AleTopNo, "ale_top_no_file"
p defined?(AleTopNo)
begin
  AleTopNo
rescue LoadError => e
  puts e.message
end
if defined?(AleTopNo)
  puts "yes"
end
