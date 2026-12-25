# spinel: not-cruby -- CRuby binds the name again
# A builtin class method an alias captured is bound again only for Time.at and
# for a wrapper whose parameters are all required ones. Another binding raises
# NotImplementedError where the statement runs, and binds nothing, where it is
# the only statement beside the alias that binds or removes the name.
def try
  yield
rescue NotImplementedError => e
  puts e.message
end

# a splat into another builtin than Time.at
try do
  class Time
    class << self
      def now_with(*args) = now_without(*args)
      alias_method :now_without, :now
      alias_method :now, :now_with
    end
  end
end
p Time.now.class, Time.now_without.class

# a visibility call on the saved name, written and computed
try do
  class Dir
    class << self
      def exist_with(path) = exist_without(path)
      alias_method :exist_without, :exist?
      alias_method :exist?, :exist_with
      private(*[:exist_without])
    end
  end
end
p Dir.exist?(".")

try do
  class Regexp
    class << self
      def escape_with(s) = escape_without(s)
      alias_method :escape_without, :escape
      alias_method :escape, :escape_with
      private(:escape_without.to_sym)
    end
  end
end
p Regexp.escape("a.b")
