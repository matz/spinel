# A rescue clause that names `P::Name` where P holds no Name raises CRuby's
# NameError when an exception reaches it, also where P is a builtin class or
# module, a constant that holds a module or a Struct class, or a first name
# that several modules nest, and where Name is a top-level exception class.
module Outer; class Err < StandardError; end; end
Al = Outer
class Missing < StandardError; end
def t
  yield
rescue NameError => e
  puts "NameError: #{e.message}"
rescue => e
  puts "other #{e.class}"
end
t { begin; raise Missing; rescue Comparable::Missing; puts "caught wrong"; end }
t { begin; raise Missing; rescue Al::Missing; puts "caught wrong"; end }
t { begin; raise Outer::Err; rescue Al::Err; puts "caught ok"; end }
module A; module Inner; end; def self.f; begin; raise Missing; rescue Inner::Missing; puts "caught wrong"; end; end; end
module B; module Inner; class Missing < StandardError; end; end; end
t { A.f }
S = Struct.new(:a)
t { begin; raise Missing; rescue S::Missing; puts "caught wrong"; end }
t { begin; raise ArgumentError; rescue Object::ArgumentError; puts "obj ok"; end }
t { begin; raise ArgumentError; rescue ::ArgumentError; puts "root ok"; end }
t { begin; raise ArgumentError; rescue String::ArgumentError; puts "wrong"; end }
t { begin; raise ArgumentError; rescue Comparable::ArgumentError; puts "wrong"; end }
t { begin; raise KeyError; rescue Hash::KeyError; puts "wrong"; end }
t { begin; raise StopIteration; rescue Enumerator::StopIteration; puts "wrong"; end }
t { begin; raise FrozenError; rescue Object::FrozenError, Kernel::RuntimeError; puts "frozen ok"; end }
t { begin; raise IOError; rescue IO::IOError; puts "wrong"; end }
t { begin; raise EOFError; rescue File::EOFError; puts "wrong"; end }
t { begin; raise Errno::EPIPE; rescue Errno::EPIPE; puts "epipe ok"; end }
t { begin; raise ZeroDivisionError; rescue Integer::ZeroDivisionError; puts "wrong"; end }
t { begin; raise FloatDomainError; rescue Float::FloatDomainError; puts "wrong"; end }
t { begin; raise UncaughtThrowError; rescue Kernel::UncaughtThrowError; puts "wrong"; end } rescue p $!
# first name several modules nest
module P1; module Inner; class E1 < StandardError; end; end; end
module P2; module Inner; class E2 < StandardError; end; end
  def self.f
    begin; raise P1::Inner::E1; rescue Inner::E1; puts "wrong"; end
  rescue NameError => e
    puts "NameError: #{e.message}"
  end
  def self.g
    begin; raise Inner::E2; rescue Inner::E2; puts "ok E2"; end
  end
end
P2.f; P2.g
class Holder; class Err < StandardError; end; X = 1; end
H2 = Holder
begin
  begin; raise Holder::Err; rescue H2::Err => e; puts "ok #{e.class}"; end
  begin; raise Holder::Err; rescue H2::Nope; puts "wrong"; end
rescue NameError => e
  puts "NameError: #{e.message}"
end
Pt = Struct.new(:x) do
  def y = 1
end
class Pt; class In < StandardError; end; end
begin
  begin; raise Pt::In; rescue Pt::In; puts "ok In"; end
  begin; raise ArgumentError; rescue Pt::Zip; puts "wrong"; end
rescue NameError => e
  puts "NameError: #{e.message}"
end
begin
  begin; raise ArgumentError, "a"; rescue Integer::Nope, ArgumentError; puts "wrong"; end
rescue NameError => e
  puts "NameError: #{e.message}"
end
begin
  begin; raise ArgumentError, "a"; rescue ArgumentError, Integer::Nope; puts "first wins"; end
rescue NameError => e
  puts "NameError: #{e.message}"
end
begin
  begin; 1; rescue Array::Nope; puts "wrong"; end
  puts "no raise, no lookup"
end
begin
  begin; raise "x"; rescue Enumerable::Lazy2 => e; puts "wrong"; end
rescue NameError => e
  puts "NameError: #{e.message} cause=#{e.cause.inspect}"
end
