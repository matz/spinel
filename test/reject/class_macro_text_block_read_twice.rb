# The method reads its block parameter as a value twice: one Proc in CRuby,
# which two block literals would not be. Not expanded.
class Opts
  PROCS = {}
  def self.memoized(key, &block)
    PROCS[key] = block
    PROCS[:again] = block
    class_eval "def #{key}() 1; end"
  end
end
class Env < Opts
  memoized(:a) { 1 }
end
p Opts::PROCS[:a].equal?(Opts::PROCS[:again])
