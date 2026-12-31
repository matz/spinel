# The cases of test/cli.rb. Each one runs in test/cli.

require "rbconfig"
require "fileutils"
require "tmpdir"

# the version of irb in IRB_LIBS, and the directories of the CRuby that
# runs the cases: its prefix and the gems of the user
IRB_VERSION = File.read(File.expand_path("../../IRB_LIBS", __dir__))[/^irb (\S+)/, 1]
CRUBY_DIRS = [RbConfig::CONFIG["prefix"], Gem.user_dir].freeze

# the caches of the ffi_source cases: one of the user, and one that others
# can write, which Fluxpinel refuses
FFI_SOURCE_CACHE = Dir.mktmpdir("fx-ffi-source")
FFI_SOURCE_OPEN_CACHE = Dir.mktmpdir("fx-ffi-source-open").tap { |d| File.chmod(0o777, d) }
at_exit { [FFI_SOURCE_CACHE, FFI_SOURCE_OPEN_CACHE].each { |d| FileUtils.rm_rf(d) } }

DESCRIPTION = /\Afluxpinel \d+ \(spinel \h+, ruby \d+\.\d+\.\d+\) \[[^\]]+\]\n/

CLI_CASES = [
  # -e, $0, __FILE__ and ARGV
  { args: ["-e", "p 1", "-e", "p 2"] },
  { args: ["-e", "p [$0, __FILE__, ARGV]", "a", "b"] },
  { args: ["-e", "exit 3"] },
  # a NameError in -e has no mark under its source, as in ruby (test/m3/name_error_mark.rb has the file)
  { args: ["-e", "begin; nil.nosuch_zzz; rescue => e; puts e.detailed_message(highlight: false); end"] },
  # the file of the program, and the arguments after it
  { args: ["args.rb", "a", "-e", "b"] },
  { args: ["--", "args.rb", "-x"] },
  # a directory as the program is a LoadError, not an empty program
  { args: ["."], err: true },
  # stdin
  { args: [], stdin: "p [$0, __FILE__, ARGV]\n" },
  { args: ["-", "a", "b"], stdin: "p [$0, __FILE__, ARGV]\n" },
  # the program ends at __END__, and it reads what follows from STDIN
  { args: ["-"], stdin: "p STDIN.gets, STDIN.read\n__END__\none\ntwo\nthree\n" },
  { args: [], stdin: "puts <<A\n__END__\nA\np $stdin.gets\n__END__\r\nrest" },
  { args: ["-"], stdin: "p STDIN.read\n__END__" },
  { args: ["-"], stdin: "p 1\n__END__ \np 2\n" },
  { args: ["-"], stdin: "p 'no newline at the end'" },
  { args: ["-"], stdin: "" },
  # $VERBOSE
  { args: ["-W0", "-e", "p $VERBOSE"] },
  { args: ["-W1", "-e", "p $VERBOSE"] },
  { args: ["-W", "-e", "p $VERBOSE"] },
  { args: ["-w", "-e", "p $VERBOSE"] },
  { args: ["-we", "p $VERBOSE"] },
  # the categories of warnings: -W:category, and what -w and -W set; a later option wins
  *[%w[-W:no-experimental], %w[-W:deprecated], %w[-W:performance -w], %w[-W:no-deprecated -w], %w[-w -W:no-deprecated],
    %w[-w -W:no-experimental], %w[-w], %w[-w -W1], %w[-W2], %w[-W0], %w[-W:deprecated -W0], %w[-W0 -W:deprecated],
    %w[-W0 -w], %w[-W0 -W], %w[-W0 -W1], %w[-W0 -W2], %w[-W0w], %w[-W:no-experimental -w], %w[-W:no-experimental -W1],
    %w[-W:performance -W0], %w[-W:strict_unused_block -W0],
    # a name in any case, with - for _, and cut short
    %w[-W:Deprecated], %w[-W:strict-unused-block], %w[-W:perf], %w[-W:no-E], %w[-W:s-u], %w[-W:d-], %w[-W:-], %w[-W:no-Deprecated],
    %w[-W:deprecatedx], %w[-W:No-experimental], %w[-W:], %w[-W:no-],
    %w[-W:bogus], %w[-W:no-bogus], %w[-W0 -W:bogus], %w[-W:bogus -W0], %w[-W1 -W:bogus], []].map do |opts|
    { args: [*opts, "-e", "p $VERBOSE, Warning.categories.map { |c| Warning[c] }"], err: true }
  end,
  # -c
  { args: ["-c", "args.rb"] },
  { args: ["-c", "bad.rb"] },
  # -I and -r
  { args: ["-I", "lib", "-e", "p $LOAD_PATH.first == File.expand_path('lib')"] },
  { args: ["-Ilib", "-Iother", "-e", "p $LOAD_PATH.first(2).map { |d| File.basename(d) }"] },
  { args: ["-r", "./lib/greet.rb", "-e", "p Greet.hi"] },
  { args: ["-r./lib/greet", "args.rb", "x"] },
  # TOPLEVEL_BINDING is there for a library of -r, and it is the scope of the main program
  { args: ["-r./lib/top", "-e", "x = 1; p TOP.equal?(TOPLEVEL_BINDING), TOP.local_variable_get(:x)"] },
  # a library of $LOAD_PATH, by its name
  { args: ["-Ilib", "-rgreet", "-e", "p Greet.hi"] },
  { args: ["-I", "lib", "-e", "p require('greet'), require('greet.rb'), Greet.hi"] },
  { args: ["-e", "$LOAD_PATH.unshift(File.expand_path('lib')); p require('greet'), Greet.hi"] },
  { args: ["-e", "begin; require 'greet'; rescue LoadError => e; p e.message; end"] },
  # RUBYLIB, after -I
  { args: ["-Iother", "-e", "p $LOAD_PATH.first(3).map { |d| File.basename(d) }"],
    env: { "RUBYLIB" => "lib:#{File.expand_path('lib', __dir__)}" } },
  { args: ["-e", "p $LOAD_PATH.first == File.expand_path('lib')"], env: { "RUBYLIB" => "lib" } },
  # the libraries of the build (build/gem_dirs.h) come last in $LOAD_PATH,
  # for every program and not only --irb: a program requires reline with
  # no RUBYLIB, and a copy of -I or RUBYLIB comes first
  { args: ["-e", "require 'reline'; puts Reline.name"], env: { "RUBYLIB" => nil }, out: /\AReline\n\z/ },
  { args: ["-Ifake_reline", "-e", "require 'reline'; p Reline::FAKE"], env: { "RUBYLIB" => nil } },
  { args: ["-e", "require 'reline'; p Reline::FAKE"], env: { "RUBYLIB" => "fake_reline" } },
  # --irb: IRB on stdin; the arguments after it are its
  # options, and HOME keeps the history out of the home of the user
  { args: ["--irb", "-f", "--nocolorize", "--noprompt"], stdin: "1 + 1\n[$0, ARGV]\nrequire 'greet'\nGreet.hi\n",
    env: { "HOME" => Dir.tmpdir, "RUBYLIB" => "lib" }, out: /^2\n.*^\["irb", \[\]\]\n.*^true\n.*^"hi"\n+\z/m },
  { args: ["-rgreet", "-Ilib", "--irb", "-f", "--nocolorize", "--noprompt"], stdin: "Greet.hi\n",
    env: { "HOME" => Dir.tmpdir }, out: /^"hi"\n+\z/ },
  # the ri driver of the completion dialog: rdoc 8.1 requires rbs there,
  # which does not load, and the input method answers nil for the driver
  { args: ["--irb", "-f", "--nocolorize", "--noprompt"],
    stdin: "IRB::RelineInputMethod.new(IRB::RegexpCompletor.new).rdoc_ri_driver.nil?\n",
    env: { "HOME" => Dir.tmpdir }, out: /^true\n+\z/ },
  # a syntax and a call that Fluxpinel does not have raise, in a session and
  # in a program, which can rescue the error
  { args: ["--irb", "-f", "--nocolorize", "--noprompt"], stdin: "undef :\"a\#{1}\"\n[1].member?(1) { 2 }\n1 + 1\n",
    env: { "HOME" => Dir.tmpdir },
    out: /unsupported undef of an interpolated name \(PM_UNDEF_NODE\) \(NotImplementedError\).*unsupported block for the builtin Array#member\? \(NotImplementedError\).*^2\n+\z/m },
  { args: ["-e", "[1].member?(1) { 2 }"], out: /\A\z/, status: 1,
    stderr: /unsupported block for the builtin Array#member\? \(NotImplementedError\)/ },
  { args: ["-e", "begin; [1].member?(1) { 2 }; rescue NotImplementedError => e; puts e.message; end; puts :after"],
    out: /\Afluxpinel: unsupported block for the builtin Array#member\?\nafter\n\z/ },
  { args: ["-e", "require 'monitor'; begin; [1].member?(1) { 2 }; rescue NotImplementedError; puts :gap; end; puts :after"],
    out: /\Agap\nafter\n\z/ },
  # a method of the program in Object is ahead of the one of Kernel, and its block is not dropped
  { args: ["-e", "class Object; def frozen? = yield; end; p 'a'.frozen? { 1 }"], out: /\A\z/, status: 1 },
  { args: ["-e", "def itself = yield; p 1.itself { 1 }"], out: /\A\z/, status: 1 },
  { args: ["-e", "class Object; def upcase = yield; end; p 'a'.upcase { 1 }"], out: /\A"A"\n\z/ },
  # a super to a builtin method that Fluxpinel lacks does not reach method_missing
  { args: ["super_unlisted.rb"],
    out: /\Acorrections: super\ninteger_at: super\nnosuch_zzz: super\n\[:hook, :nosuch_zzz\]\n\z/ },
  # a redirection of a descriptor past 2 to a descriptor of the child
  # ([:child, fd]) is a form Fluxpinel does not make: a gap, not the
  # TypeError of a path
  # a descriptor of the child that no option redirects is CRuby's ArgumentError (test/m3/spawn_child_redirect.rb has the forms that work)
  { args: ["-e", "begin; exec('true', 3 => [:child, :out]); rescue ArgumentError => e; puts e.message; end"] },
  # spawn and system take a descriptor past 2 too (fx_spawn_fork), as exec does
  { args: ["-e", "system('sh', '-c', 'echo three >&3', 3 => $stdout); p $?.exitstatus"] },
  # an irb with no prism: --irb tells of the libraries and `make libs`
  { args: ["--disable=gems", "-Iold_irb", "--irb"], out: /\A\z/, status: 1,
    stderr: /\Afluxpinel: IRB does not load \(cannot load such file -- prism\)\.\n.*irb \(1\.18 or later\).*`make libs`/m },
  # the irb of the build is the one of IRB_LIBS, and no directory of
  # $LOAD_PATH is one of CRuby
  { args: ["-e", "require 'irb'; puts IRB::VERSION"], env: { "RUBYLIB" => nil }, out: /\A#{Regexp.escape(IRB_VERSION)}\n\z/ },
  { args: ["-e", "p $LOAD_PATH.count { |d| ENV['CRUBY_DIRS'].split(':').any? { |c| d.start_with?(c) } }"],
    env: { "RUBYLIB" => nil, "CRUBY_DIRS" => CRUBY_DIRS.join(":") }, out: /\A0\n\z/ },
  # --irb-port: the program itself is the telnet client of its listener.
  # The case needs a Reline that runs on a socket (GEM_DIRS_FIRST of the
  # Makefile names its lib directory).
  { args: ["--irb-port", "0", "remote_irb.rb"], env: { "HOME" => Dir.tmpdir },
    out: /\A=> 2\n=> "abc"\n=> :twice\n=> 42\n=> 8\nabort then interrupt!\n\^C\nbye\nclosed: ""\n\z/, skip: /\Askip\n\z/ },
  { args: ["--irb-port", "x", "remote_irb.rb"], out: /\A\z/, status: 1 },
  # IO.console under a pseudo terminal, with the checks of the collector on
  # inside it: the open of /dev/tty, which a run with no terminal never
  # reaches
  { args: ["console_tty.rb"], env: { "FLUXPINEL" => File.expand_path(ARGV[0]) },
    out: /\A\[File, true, 2, true, "\/dev\/tty"\]\n2\n2\n2000\n50\nstatus 0\n\z/ },
  # a thread with its own $stdout and $stderr (the slots of src/global.c)
  { args: ["-rstringio", "-e", "o = StringIO.new; t = Thread.new { Thread.current[:fluxpinel_stdout] = o; Thread.current[:fluxpinel_stderr] = o; puts 1; $stdout.print 2; warn 3; $stderr << 4; p $stdout.equal?(o) }; t.join; puts 5; $stdout.puts 6; p o.string"],
    out: /\A5\n6\n"1\\n23\\n4true\\n"\n\z/ },
  # the engine constants: the values of spinel, frozen
  { args: ["-e", "p RUBY_ENGINE, RUBY_VERSION, RUBY_PATCHLEVEL, RUBY_PLATFORM"],
    out: /\A"spinel"\n"\d+\.\d+\.\d+"\n0\n"\w+-\w[\w-]*"\n\z/ },
  { args: ["-e", "p [RUBY_VERSION, RUBY_ENGINE, RUBY_PLATFORM, RUBY_DESCRIPTION].all?(&:frozen?)"] },
  { args: ["-e", "puts RUBY_DESCRIPTION"], out: /#{DESCRIPTION}\z/ },
  # RbConfig.ruby is this binary, by its real path
  { args: ["-e", "puts RbConfig.ruby"], out: /\A\/.*\/fluxpinel\n\z/ },
  { args: ["-e", "p RUBY_RELEASE_DATE, RUBY_REVISION.size, RUBY_COPYRIGHT.start_with?('ruby - Copyright')"],
    out: /\A"\d{4}-\d\d-\d\d"\n40\ntrue\n\z/ },
  # SIGINT and SIGTERM with no trap
  { args: ["signal_default.rb"] },
  { args: ["stdin_signal.rb"] },
  # a wrong command line
  { args: ["nofile.rb"], err: true },
  { args: ["-Z"], err: true },
  { args: ["--nosuch"], err: true },
  { args: ["-e"], err: true },
  # --enable and --disable, as ruby takes them: =list, -name, or the next
  # word. gems: Gem is not defined, and a require of rubygems defines it.
  # frozen_string_literal: each plain literal of each file is frozen. It is
  # on by default, where it is off in ruby: the cases with :out are the
  # default, and --disable gives the literals of ruby. The
  # other features of ruby (error_highlight, did_you_mean, syntax_suggest,
  # rubyopt, yjit, zjit) are accepted and change nothing: Fluxpinel has
  # none of them. A feature ruby does not know gets its two warnings.
  { args: ["--disable-gems", "-e", "p defined?(Gem); p require('rubygems'); p defined?(Gem), require('rubygems')"] },
  { args: ["--disable=gems,did_you_mean", "-e", "p defined?(Gem), defined?(RbConfig)"] },
  { args: ["--disable-did_you_mean", "-e", "p defined?(DidYouMean), defined?(Gem); p require('did_you_mean'), defined?(DidYouMean)"] },
  { args: ["--disable=all", "--enable=gems", "-e", "p defined?(DidYouMean), defined?(Gem)"] },
  # a gem of RubyGems: the directories of GEM_HOME and GEM_PATH (gems has
  # no gemspec, so ruby does not find the gem there). The newer version
  # answers, the gem that it requires is found the same way, and the lib
  # directories join $LOAD_PATH.
  { args: ["-e", "p require('tablegem'), Tablegem.report, $LOAD_PATH.last(2).map { |d| d.split('/').last(2).first }"],
    env: { "GEM_HOME" => "gems", "GEM_PATH" => nil },
    out: /\Atrue\n\["1\.10\.0", "dep"\]\n\["tablegem-1\.10\.0", "tablegem-dep-0\.3\.1"\]\n\z/ },
  { args: ["-e", "require 'tablegem/version'; p Tablegem::VERSION"],
    env: { "GEM_HOME" => nil, "GEM_PATH" => "/nope:gems" }, out: /\A"1\.10\.0"\n\z/ },
  { args: ["--disable=gems", "-e", "require 'tablegem'"], env: { "GEM_HOME" => "gems", "GEM_PATH" => nil },
    out: /\A\z/, status: 1, stderr: /cannot load such file -- tablegem \(LoadError\)/ },
  # bundler/setup: the version of locked/Gemfile.lock. The LoadError of a
  # later require names the gems of the lock that are not installed, and no
  # gem whose library Spinel has (json, io-console, prism).
  { args: ["-rbundler/setup", "-e", "p require('tablegem/version'), Tablegem::VERSION; require 'lostgem'"],
    env: { "GEM_HOME" => "gems", "GEM_PATH" => nil, "BUNDLE_GEMFILE" => "locked/Gemfile" }, out: /\Atrue\n"1\.2\.0"\n\z/, status: 1,
    stderr: /cannot load such file -- lostgem \(LoadError\)\nGems of the lockfile that are not installed: lostgem-2\.0\.0, tablegem-dep-0\.9\.0$/ },
  # a path gem with no lib, whose gemspec names another folder
  { args: ["-rbundler/setup", "-e", "require 'gonepart'"], env: { "BUNDLE_GEMFILE" => "locked/gone/Gemfile" }, out: /\A\z/, status: 1,
    stderr: /cannot load such file -- gonepart \(LoadError\)\nGems of the lockfile that are not installed: gonepart-1\.0\.0$/ },
  # a lock that has lost its first lines, and one with the marks of a merge
  { args: ["-rbundler/setup", "-e", "p 1"], env: { "BUNDLE_GEMFILE" => "locked/cut/Gemfile" }, out: /\A\z/, status: 1,
    stderr: %r{locked/cut/Gemfile\.lock is not a lockfile of Bundler \(Bundler::LockfileError\)} },
  { args: ["-rbundler/setup", "-e", "p 1"], env: { "BUNDLE_GEMFILE" => "locked/marks/Gemfile" }, out: /\A\z/, status: 1,
    stderr: %r{locked/marks/Gemfile\.lock is not a lockfile of Bundler \(Bundler::LockfileError\)} },
  { args: ["--disable=gems", "-rbundler/setup", "-e", "require 'tablegem'"],
    env: { "GEM_HOME" => "gems", "GEM_PATH" => nil, "BUNDLE_GEMFILE" => "locked/Gemfile" }, out: /\A\z/, status: 1,
    stderr: /cannot load such file -- tablegem \(LoadError\)\n(?!Gems)/ },
  # a method of Bundler that is not here: the error says so
  { args: ["-rbundler/setup", "-e", "p Bundler.respond_to?(:require); Bundler.require(:default)"],
    env: { "BUNDLE_GEMFILE" => "locked/Gemfile" }, out: /\Afalse\n\z/, status: 1,
    stderr: /undefined method 'require' for module Bundler: Fluxpinel does not have Bundler\.require \(NoMethodError\)/ },
  { args: ["--disable", "all", "-e", "p defined?(Gem)"] },
  { args: ["--enable=gems", "--disable=yjit,zjit,error_highlight,syntax_suggest,rubyopt", "-e", "p defined?(Gem)"] },
  { args: ["--enable=frozen-string-literal", "-e", "p 'a'.frozen?, \"a\#{1}\".frozen?, String.new('a').frozen?"] },
  { args: ["--enable-frozen_string_literal", "-r./frozen_lit", "-e", "p FROZEN_LIT.frozen?, 'b'.frozen?"] },
  { args: ["--disable=frozen_string_literal", "-e", "p 'a'.frozen?"] },
  { args: ["--disable=gem", "-e", "p defined?(Gem), defined?(DidYouMean)"] },
  { args: ["--disable-did_you", "-e", "p defined?(Gem), defined?(DidYouMean)"] },
  { args: ["--disable=al", "--enable=GE", "-e", "p defined?(Gem), defined?(DidYouMean)"] },
  { args: ["--disable=jit,f-s", "-e", "p 1"] },
  { args: ["-e", "p 'a'.frozen?, 'a'.equal?('a'), \"a\#{1}\".frozen?"], out: /\Atrue\ntrue\nfalse\n\z/ },
  # a literal with a `\#{}` is mutable, as in spinel, unless the `\#{}` is a
  # static string: ruby freezes this one
  { args: ["-e", "p ('a' \"\#{'b'}\").frozen?"], out: /\Atrue\n\z/ },
  { args: ["-r./frozen_lit", "-e", "p FROZEN_LIT.frozen?"], out: /\Atrue\n\z/ },
  # `# frozen_string_literal: false` leaves the literal mutable, as CRuby
  # does; with --disable, the comment of the file decides too
  { args: ["mutable_lit.rb"], out: /\Afalse\n\z/ },
  { args: ["--disable=frozen-string-literal", "mutable_lit.rb"] },
  { args: ["--disable-frozen-string-literal", "-r./frozen_lit", "-e", "p FROZEN_LIT.frozen?, 'b'.frozen?"] },
  { args: ["--disable=", "-e", "p 1"], err: true },
  { args: ["--enable", "-e", "p 1"], err: true },
  { args: ["--disable=foo", "-e", "p 1"], err: true },
  { args: ["--enable-foo", "-e", "p 1"], err: true },
  # with gems off, a require of rubygems loads rbconfig too, as the rubygems
  # of CRuby requires it, and RbConfig.ruby is this binary after either
  # require, as after the autoload
  { args: ["--disable-gems", "-e", "require 'rubygems'; p defined?(RbConfig), RbConfig::CONFIG.class, require('rbconfig')"] },
  { args: ["--disable-gems", "-e", "p require('rbconfig'), require('rubygems'), require('rbconfig'), require('rubygems')"] },
  { args: ["--disable-gems", "-e", "require 'rbconfig'; puts RbConfig.ruby"], out: /\A\/.*\/fluxpinel\n\z/ },
  { args: ["--disable-gems", "-e", "require 'rubygems'; puts RbConfig.ruby"], out: /\A\/.*\/fluxpinel\n\z/ },
  # the version and the help
  { args: ["-v"], out: /#{DESCRIPTION}\z/ },
  { args: ["--version"], out: /#{DESCRIPTION}\z/ },
  { args: ["-ve", "p $VERBOSE"], out: /#{DESCRIPTION}true\n\z/ },
  { args: ["-h"], out: /\AUsage: fluxpinel / },
  { args: ["--help"], out: /\AUsage: fluxpinel / },
  # the names of the command (src/xpin.c). ruby has no subcommand: a first
  # argument is the file of the program
  { as: "ruby", args: ["build", "a"] },
  { as: "ruby", args: ["-e", "p [$0, ARGV]", "doctor"] },
  { as: "ruby", args: ["help"], err: true },
  # fluxpinel and xpin: the name of a subcommand is the subcommand, and
  # any other first argument is the file or an option
  { args: ["doctor"], out: /\A(ok|missing) +cc\nok +build kit\n\z/ },
  { as: "xpin", args: ["doctor"], out: /\A(ok|missing) +cc\nok +build kit\n\z/ },
  { as: "xpin", args: ["doctor"], env: { "PATH" => "/nonexistent" }, out: /\Amissing +cc\nok +build kit\n\z/, status: 1 },
  { as: "xpin", args: ["help"], out: /\AUsage: xpin COMMAND .*^  build +[^(\n]*$.*^  run +[^(\n]*$.*^  check +[^(\n]*$.*^  status +[^(\n]*$.*^  console +[^(\n]*$.*^  doctor +/m },
  { as: "xpin", args: ["help"], out: /\A(?!.*not available yet)/m },
  { args: ["help"], out: /\AUsage: fluxpinel COMMAND / },
  # build is a Ruby program (lib/fluxpinel/xpin.rb); test/xpin.rb has its
  # cases. The directory of the cases has no spin.toml.
  { as: "xpin", args: ["build"], out: /\A\z/, status: 1, stderr: /\Axpin: no spin\.toml in / },
  { args: ["build"], out: /\A\z/, status: 1, stderr: /\Afluxpinel: no spin\.toml in / },
  { args: ["console"], out: /\A\z/, status: 1, stderr: /\Afluxpinel: no spin\.toml in / },
  { as: "xpin", args: ["./build", "a"], out: /\A\[:the_file_build, \["a"\]\]\n\z/ },
  { as: "xpin", args: ["--", "build"], out: /\A\[:the_file_build, \[\]\]\n\z/ },
  { as: "xpin", args: ["-e", "p ARGV", "build"], out: /\A\["build"\]\n\z/ },
  { as: "xpin", args: ["args.rb", "build"] },
  # irb: the same as --irb
  { as: "irb", args: ["-f", "--nocolorize", "--noprompt"], stdin: "1 + 1\n[$0, ARGV]\n",
    env: { "HOME" => Dir.tmpdir }, out: /^2\n.*^\["irb", \[\]\]\n/m },
  # ffi_source (test/m3/ffi_source.rb has the calls): a fragment that does
  # not compile names the log of the compiler, and a cache directory that
  # others can write is refused
  { args: ["-e", "module M; ffi_source 'int m_f(void) { return nope; }'; ffi_func :m_f, [], :int; end\n" \
                 "begin; M.m_f; rescue NotImplementedError => e; puts e.message; end"],
    env: { "FLUXPINEL_CACHE" => FFI_SOURCE_CACHE },
    out: %r{\AFFI function m_f not found \(an ffi_source did not compile: #{Regexp.escape(FFI_SOURCE_CACHE)}/\h{16}\.log\)\n\z} },
  { args: ["-e", "module M; ffi_source 'int m_g(void) { return 1; }'; ffi_func :m_g, [], :int; end\n" \
                 "begin; M.m_g; rescue NotImplementedError => e; puts e.message; end"],
    env: { "FLUXPINEL_CACHE" => FFI_SOURCE_OPEN_CACHE },
    out: /\AFFI function m_g not found \(the cache directory .* is another user's or others can write it\)\n\z/ },
  # nor does a fragment that calls a function that nothing declares, which
  # a C compiler may take with a warning alone
  { args: ["-e", "module M; ffi_source 'long m_h(void) { return (long)m_undeclared(); }'; ffi_func :m_h, [], :long; end\n" \
                 "begin; M.m_h; rescue NotImplementedError => e; puts e.message; end"],
    env: { "FLUXPINEL_CACHE" => FFI_SOURCE_CACHE },
    out: /\AFFI function m_h not found \(an ffi_source did not compile: / },
  # Marshal of a Time subclass with a dump or load hook is a gap: the form of
  # a plain Time would be the wrong data
  *["def _dump(l) = ''", "def self._load(s) = now"].map do |hook|
    { args: ["-e", "class A < Time; #{hook}; end; Marshal.dump(A.at(0))"],
      out: /\A\z/, status: 1, stderr: /unsupported Marshal of A, a Time subclass with/ }
  end,
].freeze
