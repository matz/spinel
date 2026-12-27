# The label of a block tells the scope it is written in, also when the scope has ended
require "tmpdir"
path = File.join(Dir.mktmpdir, "b.rb")
File.write(path, <<~'R')
  $h = []
  def keep(&b) = $h << b
  keep { keep { puts caller(0)[0][/in .*/] } }
  keep { puts caller(0)[0][/in .*/] }
  module Q; $h << proc { puts caller(0)[0][/in .*/] }; end
  class QC
    $h << proc { puts caller(0)[0][/in .*/] }
    class << self
      $h << lambda { puts caller(0)[0][/in .*/] }
      class In; $h << proc { [1].each { puts caller(0)[0][/in .*/] } }; end
    end
    def m = proc { [1].map { puts caller(0)[0][/in .*/] } }
    def self.s = proc { puts caller(0)[0][/in .*/] }
    [1].each { puts caller(0)[0][/in .*/] }
    define_method(:dm) { puts caller(0)[0][/in .*/] }
    define_method(:dn) { [1].each { puts caller(0)[0][/in .*/] } }
  end
  $h << QC.new.m << QC.s
  BEGIN { puts caller(0)[0][/in .*/] }
R
load path
puts "-- later"
a = $h.dup
a.each(&:call)
$h.last.call
Object.new.instance_exec(&a[1])
QC.new.dm
QC.new.dn
puts "-- main file"
class MM
  [1].each { puts caller(0)[0][/in .*/] }
  P = proc { puts caller(0)[0][/in .*/]; p caller_locations(0, 1)[0].base_label }
end
MM::P.call
x = proc { proc { puts caller(0)[0][/in .*/] } }
x.call.call
def later = [1].map { proc { puts caller(0)[0][/in .*/] } }[0]
later.call
Thread.new { puts caller(0)[0][/in .*/] }.join
MM.class_eval { puts caller(0)[0][/in .*/] }
MM.class_exec(&x.call)
eval("proc { puts caller(0)[0][/in .*/] }").call
f = Fiber.new { puts caller(0)[0][/in .*/] }
f.resume
module Oa; class Ob; puts caller(0)[0][/in .*/]; [1].each { puts caller(0)[0][/in .*/]; p caller_locations(0, 1)[0].label }; end; end
class Oa::Oc; puts caller(0)[0][/in .*/]; end
File.delete(path)
Dir.rmdir(File.dirname(path))

# a class body has the name as written, also through another constant
def lb = caller_locations(1, 1)[0].label
module Aa; class B; end; module M; end; end
C = Aa::B
class C; puts lb; [1].each { puts lb }; P = proc { puts lb; puts caller_locations(0, 1)[0].base_label }; end
C::P.call
N = Aa::M
module N; puts lb; [1].each { puts lb }; end
class Aa::B; puts lb; [1].each { puts lb }; end
module Aa; class B; puts lb; [1].each { puts lb }; end; end
D = Class.new
class D; puts lb; [1].each { puts lb }; end
E1 = D
class E1; puts lb; end
class ::Aa::B; puts lb; end
class C::Inner; puts lb; end
class String; puts lb; end
S2 = String
class S2; puts lb; [1].each { puts lb }; end
D.class_eval { puts lb }
begin; class C; raise "x"; end; rescue => e; puts e.backtrace[0][/in .*/]; end
