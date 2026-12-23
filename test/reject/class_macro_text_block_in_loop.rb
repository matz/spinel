# The method reads its block parameter inside a residual loop: each pass
# would make a new Proc from `proc { ... }`, unlike CRuby's single Proc.
class Opts
  SAVED = []
  def self.memoized(key, &block)
    while SAVED.size < 2
      SAVED << block
    end
    class_eval "def #{key}() 1; end"
  end
end
class Env < Opts
  memoized(:a) { 10 }
end
p Opts::SAVED[0].equal?(Opts::SAVED[1])
