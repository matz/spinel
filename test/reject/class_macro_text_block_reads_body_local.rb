# The block the method keeps reads a local of the class body, which the
# statement placed for the method's does not have. Not expanded.
class Opts
  PROCS = {}
  def self.memoized(key, &block)
    raise ArgumentError, "need a block" unless block
    PROCS[key] = block
    class_eval "def #{key}() PROCS[:#{key}].call + 1; end"
  end
end
class Env < Opts
  factor = 10
  memoized(:a) { factor * 2 }
end
p Env.new.a
