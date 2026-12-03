# spinel: not-cruby -- exercises --strict-require with rescued missing requires
require "tmpdir"

dir = File.join(Dir.tmpdir, "spinel_strict_req_#{Process.pid}")
Dir.mkdir(dir)
begin
  # 1. Literal const_set in an included hook does not block --strict-require
  const_set_rb = File.join(dir, "const_set.rb")
  File.write(const_set_rb, <<~'RUBY')
    module Llm
      def self.available?
        require "a_library_not_in_the_build"
        true
      rescue LoadError
        false
      end
    end
    module Policy
      def self.included(base) = base.const_set(:APR, "result")
    end
    class PostPolicy
      include Policy
    end
    puts PostPolicy::APR
    p Llm.available?
  RUBY
  cs_bin = File.join(dir, "const_set")
  ok = system("bin/spinel", "--strict-require", "-o", cs_bin, const_set_rb,
              out: File::NULL, err: File::NULL)
  puts "const_set_build=#{ok}"
  puts IO.popen([cs_bin], &:read)

  # 2. Computed public_send (0, 2, and splatted args) does not block --strict-require
  psend_rb = File.join(dir, "psend.rb")
  File.write(psend_rb, <<~'RUBY')
    module Llm
      def self.available?
        require "a_library_not_in_the_build"
        true
      rescue LoadError
        false
      end
    end
    class Greeter
      def hello = "hi"
      def add(a, b) = a + b
    end
    name = ARGV.first || "hello"
    op = ARGV[1] || "add"
    xs = [3, 4]
    puts Greeter.new.public_send(name)
    puts Greeter.new.public_send(op, 10, 20)
    puts Greeter.new.public_send(op, *xs)
    p Llm.available?
  RUBY
  ps_bin = File.join(dir, "psend")
  ok = system("bin/spinel", "--strict-require", "-o", ps_bin, psend_rb,
              out: File::NULL, err: File::NULL)
  puts "psend_build=#{ok}"
  puts IO.popen([ps_bin], &:read)

  # 3. Missing require after earlier statement / in second rescue clause / inside if
  after_rb = File.join(dir, "after.rb")
  File.write(after_rb, <<~'RUBY')
    def probe
      x = 1
      require "a_library_not_in_the_build"
      x
    rescue ArgumentError
      -1
    rescue LoadError
      x + 1
    end
    p probe
  RUBY
  af_bin = File.join(dir, "after")
  ok = system("bin/spinel", "--strict-require", "-o", af_bin, after_rb,
              out: File::NULL, err: File::NULL)
  puts "after_build=#{ok}"
  puts IO.popen([af_bin], &:read)

  # 4. Negative cases must still be refused under --strict-require
  negatives = [
    ["unrescued", 'require "a_library_not_in_the_build"'],
    ["standard_error", "begin\n  require \"a_library_not_in_the_build\"\nrescue StandardError\n  false\nend"],
    ["modifier", 'require "a_library_not_in_the_build" rescue false'],
    ["const_set_load_error", <<~'RUBY'],
      module Shadow
        def self.included(base) = base.const_set(:LoadError, Class.new(StandardError))
      end
      class Holder
        include Shadow
      end
      begin
        require "a_library_not_in_the_build"
      rescue LoadError
        false
      end
    RUBY
    ["send_const_set_load_error", <<~'RUBY'],
      module Shadow
        def self.included(base) = base.send(:const_set, :LoadError, Class.new(StandardError))
      end
      class Holder
        include Shadow
      end
      begin
        require "a_library_not_in_the_build"
      rescue LoadError
        false
      end
    RUBY
    ["missing_in_rescue", <<~'RUBY'],
      begin
        require "a_library_not_in_the_build"
      rescue LoadError
        require "also_missing"
      end
    RUBY
    ["earlier_undef_const", <<~'RUBY'],
      begin
        require "a_library_not_in_the_build"
      rescue UndefinedProbeError
        nil
      rescue LoadError
        false
      end
    RUBY
    ["same_clause_undef_const", <<~'RUBY'],
      begin
        require "a_library_not_in_the_build"
      rescue UndefinedProbeError, LoadError
        false
      end
    RUBY
    ["earlier_raising_expr", <<~'RUBY'],
      begin
        require "a_library_not_in_the_build"
      rescue raise("boom")
        nil
      rescue LoadError
        false
      end
    RUBY
    ["computed_const_set_load_error", <<~'RUBY'],
      Object.const_set(ARGV.fetch(0, "LoadError"), Class.new(StandardError))
      begin
        require "a_library_not_in_the_build"
      rescue LoadError
        false
      end
    RUBY
  ]
  negatives.each do |label, src|
    rb = File.join(dir, "neg_#{label}.rb")
    File.write(rb, src)
    ok = system("bin/spinel", "--strict-require", "-S", "-o", File.join(dir, "neg_#{label}.c"), rb,
                out: File::NULL, err: File::NULL)
    puts "reject=#{label}:#{!ok}"
  end
ensure
  Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
