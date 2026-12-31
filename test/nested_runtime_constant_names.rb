# A class's own constant of a name the runtime defines (ARGV, STDOUT, DATA,
# RUBY_VERSION) is read in the class; a read outside it means the runtime's.
module M
  DATA = %w[a b]
  STDOUT = :out
  RUBY_VERSION = "mine"
  ARGV = [3]
  ENV = { "K" => 1 }
  def self.all = [DATA, STDOUT, RUBY_VERSION, ARGV, ENV["K"]]
  class In
    def all = [DATA, STDOUT, RUBY_VERSION, ARGV, ENV["K"]]
  end
  class Sub
    ARGV = 7
    def a = ARGV
  end
end
class Inc
  include M
  def all = [DATA, STDOUT, ARGV]
end
p M.all, M::In.new.all, M::Sub.new.a, Inc.new.all
p M::DATA, M::STDOUT, M::ARGV, M.const_get(:ARGV), M.constants.sort, M.const_defined?(:DATA)
p ARGV, STDOUT.class, RUBY_VERSION.class, ENV["NO_SUCH_K"], ::ARGV, defined?(DATA), $stdout == STDOUT
class C < M::In
  ARGF = 1
  def b = ARGF
end
p C.new.b, C::ARGF, ARGF.class
STDOUT.puts "x"
