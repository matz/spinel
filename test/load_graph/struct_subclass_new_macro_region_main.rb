# A `class Env < Opts.new(:a, :b)` macro expansion in a program with a second
# load region: region settlement must preserve the detached superclass
# reference `Opts` at the class header's point so `Env` still resolves `Opts`'s
# class method `memoized`.
def load_extra = require_relative("struct_subclass_new_macro_region_lib")

$procs = {}

class Opts < Struct
  def self.memoized(key, &block)
    $procs[key] = block
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def #{key}() fetch_or_make(:#{key}); end
    RUBY
  end

  def fetch_or_make(key) = self[key] || $procs[key].call
end

class Env < Opts.new(:a, :b)
  memoized(:a) { 10 }
end

e = Env.new(nil, 4)
p e.a, e.b, Env.new(7, 1).a
p $procs.keys, $procs[:a].call
load_extra
p EXTRA_TAG
