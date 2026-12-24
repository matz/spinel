# A rescue clause asks the === of its class or module, one of the program
# too, and `=>` writes to a target of any kind.
class ParamError < StandardError
  def self.===(other)
    super || other.is_a?(IOError) || other.is_a?(KeyError)
  end
end
class Kin < ParamError; end
module Retryable
  def self.===(e) = e.message.start_with?("retry")
end
def try(k, e)
  raise e
rescue *[k], ZeroDivisionError => x
  p [:taken, x.class, x.message]
rescue => x
  p [:passed, x.class]
end
try(ParamError, IOError.new("a"))
try(ParamError, KeyError.new("b"))
try(ParamError, ParamError.new("c"))
try(ParamError, ArgumentError.new("d"))
try(Kin, IOError.new("e"))
try(Retryable, RuntimeError.new("retry now"))
try(Retryable, RuntimeError.new("stop"))
begin
  begin
    raise IOError, "own"
  rescue ParamError, EOFError => e
    raise "next"
  end
rescue => e
  p e.message, e.cause.class
end
class Refuse < StandardError
  def self.===(e) = raise(TypeError, "asked")
end
begin
  begin
    raise "x"
  rescue Refuse
    p :no
  end
rescue TypeError => e
  p e.message
end
Holder = Struct.new(:error)
class Targets
  attr_reader :list
  def run
    h = Holder.new
    begin; raise "attr"; rescue => h.error; end
    a = []
    i = 1
    begin; raise "index"; rescue => a[i]; end
    begin; raise "gvar"; rescue => $kept; end
    begin; raise "ivar"; rescue => @iv; end
    begin; raise "cvar"; rescue => @@cv; end
    p h.error, a, $kept, @iv, @@cv
  end
end
Targets.new.run

# $! in the === of a class of the clause
class Bang < StandardError
  def self.===(x) = $!.message == x.message
end
begin
  raise "outer"
rescue
  begin
    raise Bang, "inner"
  rescue Bang => e
    p e.message, $!.message
  end
  p $!.message
end
p $!
class RaisingMatch < StandardError; def self.===(x) = raise("in ==="); end
begin
  begin
    raise "first"
  rescue RaisingMatch
  end
rescue => e
  p e.message, e.cause.message
end
p $!
