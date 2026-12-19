# A class written over a Struct subclass's new calls that subclass's class
# method, which evals a text for the name it is given.
$procs = {}

class Opts < Struct
  def self.memoized(key, &block)
    $procs[key] = block
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def #{key}() fetch_or_make(:#{key}); end
    RUBY
  end

  def fetch_or_make(key) = self[key] || $procs[key].call

  def self.plain(key)
    class_eval "def #{key}_twice = #{key} * 2"
  end
end

class Env < Opts.new(:a, :b)
  memoized(:a) { 10 }
  plain(:b)
end

e = Env.new(nil, 4)
p e.a, e.b, e.b_twice
p Env.new(7, 1).a
p $procs.keys, $procs[:a].call
p Env.instance_method(:a).source_location[1]
